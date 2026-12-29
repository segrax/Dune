#include "hud.h"
#include "panel.h"
#include "game.h"
#include "play.h"
#include "actors.h"
#include "dispatch.h"
#include "archive.h"
#include "text.h"
#include "state.h"
#include "timegame.h"
#include "transition.h"
#include "map.h"
#include <stdio.h>
#include "sprite.h"
#include <stdlib.h>
#include <string.h>

/* 1DC6A and DS:2584. Hotspot, 16 AND masks, 16 XOR masks.
   Apply to the display copy so pointer motion cannot alter movie deltas. */
void hud_cursor(unsigned *pixels,int x,int y,unsigned shape)
{
    if (!pixels || shape>=6) return;
    const CursorShape *p=&cursor_shapes[shape];
    x-=p->hot_x;
    y-=p->hot_y;
    for (int j=0;j<16;++j) {
        if ((unsigned)(y+j)>=200) continue;
        unsigned keep=p->and_mask[j], invert=p->xor_mask[j];
        for (int i=0;i<16;++i) {
            if ((unsigned)(x+i)>=320) continue;
            unsigned *pixel=pixels+320*(y+j)+x+i, bit=32768u>>i;
            if (!(keep&bit)) *pixel=0;
            if (invert&bit) *pixel^=0xffffff;
        }
    }
}

/* DNVGA 38DD. The exclusive rectangle at DS:SI in AL. The address
   routine at 0C10 starts any lower top at row 199, and writes stay
   within the 64K segment. */
void vga_fill_rect(uint8_t *screen,int left,int top,int right,int bottom,uint8_t colour)
{
    if (right<=left) return;
    if ((unsigned)top>=200) top=199;
    for (int y=top;y<bottom;++y)
        for (int x=left;x<right;++x) {
            unsigned at=(320u*(unsigned)y+(unsigned)x)&0xffff;
            if (at<64000) screen[at]=colour;
        }
}

/* 1D48A. AX is the command and CL the row. Bit 80h of the row's flag
   byte marks an enabled command for the keyboard pointer. Selection
   (8000h) exchanges ink and paper on enabled rows. The paper fills
   from the pen to the exclusive right edge at 227 over seven lines.
   A LABEL replaces the command text. Without one, a slot row's text is
   the copy 1B2C4 edited: DOS dates the resource itself, so every
   redraw of the row (the hover at 1D5F8/1D60A too) shows the day. */
static void draw_command_row(uint8_t *screen,unsigned command,int row,const char *label)
{
    PanelControl *item=&ui.command_rows[row];
    uint8_t ink, paper=0xf3;
    select_small_font();
    set_text_position(93,item->bounds.top+1);
    item->flags&=(uint16_t)~0x80;
    if (command&COMMAND_ID) {
        ink=0xf5;
        if (!(command&COMMAND_DISABLED)) {
            item->flags|=0x80;
            ink=0xfa;
            if (command&COMMAND_SELECTED) {
                uint8_t swap=paper;
                paper=ink;
                ink=swap;
            }
        }
        text_colours=(uint16_t)(ink|paper<<8);
        const uint8_t *end=NULL, *s=NULL;
        uint8_t buffer[256];
        if (!label) label=slot_row_label((uint16_t)command);
        if (label) {
            size_t n=0;
            for (; *label && n<sizeof buffer-1; ++label) buffer[n++]=(uint8_t)*label;
            buffer[n++]=0xff;
            s=buffer;
            end=buffer+n;
        }
        else s=get_text_pointer(command&COMMAND_ID,&end);
        draw_character(screen,' ');
        if (s) draw_text_string(screen,s,end);
    }
    else text_colours=(uint16_t)((text_colours&0xff)|paper<<8);
    int x, y;
    get_text_position(&x,&y);
    vga_fill_rect(screen,x,y,227,y+7,paper);
}

void hud_command_label(uint8_t *screen,int row,unsigned command,const char *label)
{
    draw_command_row(screen,command,row,label);
}

/* Port only. These rows come from the port's own menu[], not from the
   table at [21DA], so 1D50F has no rows of its own to redraw over them
   (DCE8=0) and highlight_command paints their hover instead. A held
   scene (4774) keeps its rows: 1D50F blinks row 0 of 12EBF's table
   whatever the pointer is over. */
void hud_commands(unsigned char *screen, const unsigned commands[5])
{
    for (int i=0;i<5;++i) draw_command_row(screen,commands[i],i,NULL);
    if (!session.scripted_scene) {
        runtime.menu_rows=0;
        runtime.hover_row=0xff;
    }
}

/* 1D50F update_command_hover, DX=X and BX=Y. The hover row DCE7 is
   chosen as follows:
   - while a scene is held (4774), the row in 4775 (0 or FFh);
   - in the room menu 1F0E on foot, the row whose command is the
     speaker (portrait 1BF0), the figure or aircraft under the pointer
     (19285/192C9) or the prospector (17h);
   - in the conversation menu 1F7E, row 0 for the caption 1BE2 or the
     portrait 1BF0 (while the caption is shown), then, while the portrait
     is shown, row 3 for the viewport 1BFE and row 2 for the speaking
     companion's portrait;
   - otherwise the command row the pointer is in (1B48).
   A changed row is redrawn plain and the new one selected. DOS hides
   the pointer around the redraw (1DBB2/1DBEC); the port draws the
   pointer on the display copy, so the page needs no hiding. */
int update_command_hover_at(int x,int y)
{
    uint16_t dx=(uint16_t)x, bx=(uint16_t)y, bp, ax, handler;
    unsigned cx;
    uint8_t cl, al;
    const PanelControl *di;
    if (!session.scripted_scene) goto not_held;
    cl=session.scene_blink;
    goto tail;
not_held: /* 1D523 */
    bp=get_active_menu_table();
    if (bp!=MENU_ROOM || world.flight) goto conversation;
    di=&ui.portrait;
    if ((int8_t)di->flags<0) {
        int inside=point_inside_panel_rectangle(&di->bounds,dx,bx);
        cx=session.speaker;
        if (inside) goto command;
    }
    if (!pick_room_actor_or_aircraft(dx,bx,&cx)) goto conversation;
    al=(uint8_t)cx;
    if (al<0x0f) goto command;
    al=(uint8_t)(al-0x0f+1);
    if (al==session.prospector_slot) cx=0x17;
command: /* 1D55D */
    bp=(uint16_t)(cx+0x78);
    cx=0;
    do {
        if (get_command_row((uint8_t)cx,&handler)==bp) { cl=(uint8_t)cx; goto tail; }
        ++cx;
    } while ((uint8_t)cx<runtime.menu_rows);
    goto none;
conversation: /* 1D575 */
    if (bp!=MENU_CONVERSATION) goto rows;
    if ((int8_t)ui.caption.flags>=0) goto portrait;
    cl=0;
    if (point_inside_panel_rectangle(&ui.caption.bounds,dx,bx)) goto tail;
    if (point_inside_panel_rectangle(&ui.portrait.bounds,dx,bx)) goto tail;
portrait: /* 1D593 */
    if ((int8_t)ui.portrait.flags>=0) goto rows;
    cl=3;
    if (point_inside_panel_rectangle(&ui.viewport.bounds,dx,bx)) goto tail;
    if (!pick_companion_portrait(dx,bx,&cx)) goto rows;
    cl=2;
    if (cx==session.speaker) goto tail;
rows: /* 1D5B1 pick_conversation_command */
    if (bx<0x98) goto none;
    cl=0xff;
    di=ui.command_rows;
    if (dx<di->bounds.left) goto tail;
    if (dx>=di->bounds.right) goto tail;
    cl=0;
    do {
        if (bx<=di->bounds.top) goto none;
        if (bx<=di->bounds.bottom) goto tail;
        ++di;
        ++cl;
    } while (cl<runtime.menu_rows);
none: /* 1D5DB */
    cl=0xff;
tail: /* 1D5DD */
    al=cl;
    cl=runtime.hover_row;
    runtime.hover_row=al;
    if (al==cl) return 0;
    if ((int8_t)cl>=0 && cl<runtime.menu_rows) {
        ax=get_command_row(cl,&handler);
        draw_command_row(page,ax,cl,NULL);
    }
    if (al<runtime.menu_rows) {
        ax=get_command_row(al,&handler);
        draw_command_row(page,ax|COMMAND_SELECTED,al,NULL);
    }
    return 1;
}

/* 1D410, the tail of 1D397, and 1D886 of game_event_loop: the pointer
   in DC36/DC38. */
int update_command_hover(void)
{
    return update_command_hover_at(runtime.pointer_x,runtime.pointer_y);
}

/* 1D64E clear_command_hover: the pointer at 0,0, which no row holds. */
int clear_command_hover(void)
{
    return update_command_hover_at(0,0);
}

/* 11797. Repaint the overlap between the movie and the controls. */
int hud_panel_animation(uint8_t *screen,unsigned frame)
{
    size_t size;
    uint8_t *tiles=archive_load("ICONES.HSQ",&size);
    if (!tiles) return 0;
    unsigned unused[256]={0};
    int ok=sprite_draw(tiles,size,15,screen,unused,126,148) &&
           sprite_draw(tiles,size,16+frame,screen,unused,150,137);
    free(tiles);
    return ok;
}

static PanelBackdrop panel_backdrop;

PanelBackdrop hud_panel_background(void)
{
    return panel_backdrop;
}

void hud_panel_capture(PanelBackdrop *saved,const uint8_t *screen)
{
    for (int y=0;y<23;++y)
        memcpy(saved->pixels[y],screen+320*(137+y)+150,20);
}

/* Port: retain the area of DBDE used by 117BE, including the first
   HNM frame decoded to DBDE at 1CA30 before 1C902 covers it. */
void hud_save_panel_background(const uint8_t *screen)
{
    hud_panel_capture(&panel_backdrop,screen);
}

/* 117BE. The compact snapshot at 11834 ends above the fixed trim.
   A normal redraw restores the complete rectangle from the still page. */
int hud_panel_refresh(uint8_t *screen,const PanelBackdrop *background,unsigned frame,int compact)
{
    if (!screen || !background || frame>10) return 0;
    for (int y=137;y<(compact ? 147 : 160);++y)
        memcpy(screen+320*y+150,background->pixels[y-137],20);
    return hud_panel_animation(screen,frame);
}

/* 117BE on the live screen. CE66 selects the ten saved rows in
   CD9E instead of the full 1E6E rectangle. The second 11797 call
   belongs to 1C4FB and only 1E6E is transferred to the front page. */
int hud_panel_pose(uint8_t *screen,unsigned frame,int compact)
{
    static const PanelBounds panel_bounds={150,137,170,160};
    uint8_t back[64000];
    if (!screen || frame>10) return 0;
    world.panel_frame=(uint8_t)frame;
    if (!copy_front_rectangle(back,screen,&panel_bounds)) return 0;
    if (!hud_panel_refresh(back,&panel_backdrop,frame,compact)) return 0;
    return present_screen_rectangle(screen,back,&panel_bounds);
}

int hud_panel_step(uint8_t *screen,unsigned frame)
{
    return hud_panel_pose(screen,frame,0);
}

/* 11860 and 15A1A. The old and new pages use different snapshots
   underneath the centrepiece. Keep the effect off the live page so
   a click can immediately use the destination's menu and controls. */
enum { PANEL_STEP_MS=8*5 };
static struct {
    uint8_t outgoing[64000],incoming[64000],screen[64000];
    unsigned previous[256],next[256],colors[256];
    PanelBackdrop backdrop;
    unsigned depth,elapsed;
    int captured,active,instructions;
    /* 1181E's poses on the outgoing screen, then 1C108's transition. */
    PanelBackdrop out_backdrop;
    unsigned transition,rewind;
} view;

/* Port: the captured view will animate 117E6 after the dissolve. */
int hud_view_captured(void)
{
    return view.captured;
}

void hud_view_cancel(void)
{
    if (view.transition) runtime.menu_transition=0; /* 1C131 */
    view.active=view.captured=0;
    view.transition=0;
}

const uint8_t *hud_view_frame(const unsigned **colors)
{
    if (!view.active) return NULL;
    if (colors) *colors=view.colors;
    return view.screen;
}

/* 11843. Any nonzero pose goes first to nine, then to eight after
   one wait. The first dissolve pass follows pose eight immediately. */
void hud_view_capture(const uint8_t *screen,const unsigned *colors,unsigned depth)
{
    hud_view_cancel();
    if (!screen || !colors) return;
    memcpy(view.outgoing,screen,sizeof view.outgoing);
    memcpy(view.previous,colors,sizeof view.previous);
    view.out_backdrop=panel_backdrop;
    view.depth=depth ? 8 : 0;
    if (depth) {
        memcpy(view.screen,screen,sizeof view.screen);
        memcpy(view.colors,colors,sizeof view.colors);
        if (!hud_panel_refresh(view.screen,&panel_backdrop,9,0) ||
            !hud_panel_refresh(view.outgoing,&panel_backdrop,8,0)) return;
    }
    view.captured=1;
}

static int draw_view_change(unsigned elapsed)
{
    if (view.transition) {
        unsigned rewind=view.rewind*PANEL_STEP_MS;
        if (elapsed<rewind) {
            if (!hud_panel_refresh(view.outgoing,&view.out_backdrop,
                                   view.rewind-1-elapsed/PANEL_STEP_MS,0)) return 0;
            memcpy(view.screen,view.outgoing,sizeof view.screen);
            memcpy(view.colors,view.previous,sizeof view.colors);
            return 1;
        }
        if (view.rewind && !hud_panel_refresh(view.outgoing,&view.out_backdrop,0,0)) return 0;
        /* DNVGA 3130 2596: the squeeze copies the front page to DBDE,
           under the next 117BE. */
        if (view.transition==4) hud_panel_capture(&panel_backdrop,view.outgoing);
        memcpy(view.screen,view.incoming,sizeof view.screen);
        memcpy(view.colors,view.next,sizeof view.colors);
        transition_draw(view.transition,elapsed-rewind,0,view.outgoing,view.previous,
                        view.screen,view.colors);
        return 1;
    }
    memcpy(view.screen,view.incoming,sizeof view.screen);
    memcpy(view.colors,view.next,sizeof view.colors);
    if (elapsed<DISSOLVE_MS) {
        transition_draw(0x34,elapsed,0,view.outgoing,view.previous,view.screen,view.colors);
        return 1;
    }
    if (view.instructions) map_instruction_panel(view.screen);
    /* 117E6 increments the panel before each wait, including the last. */
    unsigned pose=view.depth+1+(elapsed-DISSOLVE_MS)/PANEL_STEP_MS;
    return hud_panel_refresh(view.screen,&view.backdrop,pose,0);
}

int hud_view_begin(const uint8_t *screen,const unsigned *colors)
{
    if (!view.captured || !screen || !colors) {
        hud_view_cancel();
        return 0;
    }
    view.captured=view.transition=0;
    view.backdrop=panel_backdrop;
    memcpy(view.incoming,screen,sizeof view.incoming);
    memcpy(view.next,colors,sizeof view.next);
    /* 15A37. The window already has the interactive page. Dissolve
       the clean landscape, then show the prompt as the panel rises. */
    const uint8_t *landscape=play_on_map() ? map_unobscured_page() : NULL;
    view.instructions=landscape!=NULL;
    if (landscape) memcpy(view.incoming,landscape,320*152);
    if (!hud_panel_refresh(view.incoming,&view.backdrop,view.depth,0)) return 0;
    view.elapsed=0;
    view.active=view.depth!=0 || draw_view_change(0);
    return view.active;
}

/* 1C0D5 run_backdrop_effect TYPE on RECT, from the captured screen to
   SCREEN, which stands for the back buffer DBD6. DNVGA 33CA and 3429
   copy every step without a wait (BP=CE7A goes unread), so the effect
   is over when 1C0D5 returns and the window shows SCREEN. */
int hud_view_effect(unsigned type,const PanelBounds *bounds,const uint8_t *screen,const unsigned *colors)
{
    if (!view.captured || !screen || !colors) {
        hud_view_cancel();
        return 0;
    }
    memcpy(view.screen,view.outgoing,sizeof view.screen);
    unsigned rect[4]={bounds->left,bounds->top,bounds->right,bounds->bottom};
    unsigned steps=backdrop_effect(type,rect,(unsigned)-1,screen,view.screen);
    hud_view_cancel();
    return steps!=0;
}

/* 1181E rewind_panel_animation from pose REWIND of the captured screen,
   one pose per eight ticks, then 1C108 draw_with_transition(TYPE) to
   SCREEN, the back buffer. Transition 4 (3130) rewinds the panel; 2Ah (2EEA) leaves it up. */
int hud_view_transition(unsigned type,unsigned rewind,const uint8_t *screen,const unsigned *colors)
{
    if (!view.captured || !screen || !colors || (type!=4 && type!=0x2a) || rewind>10) {
        hud_view_cancel();
        return 0;
    }
    view.captured=0;
    runtime.menu_transition=0x80; /* 1C108 */
    view.transition=type;
    view.rewind=rewind;
    memcpy(view.incoming,screen,sizeof view.incoming);
    memcpy(view.next,colors,sizeof view.next);
    view.elapsed=0;
    view.active=draw_view_change(0);
    if (!view.active) hud_view_cancel();
    return view.active;
}

/* Advance by wall time, skipping missed presentation deadlines.
   Report completion as a change so the live page becomes visible. */
int hud_view_advance(unsigned delta_ms)
{
    if (!view.active) return 0;
    if (view.transition) {
        unsigned end=view.rewind*PANEL_STEP_MS+(view.transition==0x2a ? SPIRAL_MS : SQUEEZE_MS);
        if (delta_ms>=end-view.elapsed) {
            hud_view_cancel();
            return 1;
        }
        view.elapsed+=delta_ms;
        if (!draw_view_change(view.elapsed)) hud_view_cancel();
        return 1;
    }
    unsigned dip=view.depth ? PANEL_STEP_MS : 0;
    unsigned end=dip+DISSOLVE_MS+(10-view.depth)*PANEL_STEP_MS;
    unsigned before=view.elapsed;
    if (delta_ms>=end-before) {
        hud_view_cancel();
        return 1;
    }
    view.elapsed+=delta_ms;
    if (view.elapsed<dip) return 0;
    unsigned t=view.elapsed-dip;
    unsigned interval=t<DISSOLVE_MS ? PASS_MS : PANEL_STEP_MS;
    if (before>=dip && (before-dip)/interval==t/interval) return 0;
    if (!draw_view_change(t)) hud_view_cancel();
    return 1;
}

/* 1D200 draw_panel_item. The low flag byte controls visibility
   separately from input. In particular the emblem is visible but not
   clickable. Flag 40h first clears the rectangle through DNVGA 38D9,
   which is the 38DD fill with colour 0. DOS selects the front buffer
   around the item, the port has a single page. */
static int draw_panel_item(const uint8_t *tiles,size_t size,uint8_t *screen,
                           unsigned *pal,const PanelControl *item)
{
    const PanelBounds *r=&item->bounds;
    if (item->flags&0x40) vga_fill_rect(screen,r->left,r->top,r->right,r->bottom,0);
    return (item->flags&0x20) || item->sprite==0xffff ||
        sprite_draw(tiles,size,item->sprite,screen,pal,r->left,r->top);
}

/* 1D1F2 draw_panel_items. 1C137 selects ICONES first, here the
   callers pass the loaded sheet. */
static int draw_panel_items(const uint8_t *tiles,size_t size,uint8_t *screen,
                            unsigned *pal,const PanelControl *item,unsigned count)
{
    for (;count;--count,++item)
        if (!draw_panel_item(tiles,size,screen,pal,item)) return 0;
    return 1;
}

/* 1D1F2 with the caller's SI and CX over a sheet already selected,
   as 1D262 and 1D279 of the side-panel steps call it. */
int hud_draw_item_list(const uint8_t *tiles,size_t size,uint8_t *screen,
                       const PanelControl *item,unsigned count)
{
    unsigned unused[256]={0};
    return draw_panel_items(tiles,size,screen,unused,item,count);
}

/* 1D1F2 with SI 1AE6: 1C137 selects ICONES, then CX items from the
   start of 1AE4's list. */
int hud_draw_panel_items(uint8_t *screen,unsigned *pal,unsigned count)
{
    if (!screen || !pal || count>hud_item_count) return 0;
    size_t size;
    uint8_t *tiles=archive_load("ICONES.HSQ",&size);
    if (!tiles) return 0;
    int ok=draw_panel_items(tiles,size,screen,pal,ui.panel_items,count);
    free(tiles);
    return ok;
}

/* 10086. Clear the back page, walk 1AE4 on the front, then lay the
   current panel pose over the seam before entering the first room. */
int hud_prepare_initial_panel(uint8_t *screen,unsigned *pal)
{
    if (!screen || !pal) return 0;
    memset(screen,0,320*200);                                     /* 10089 */
    size_t size;
    uint8_t *tiles=archive_load("ICONES.HSQ",&size);
    if (!tiles) return 0;
    int ok=draw_panel_items(tiles,size,screen,pal,ui.panel_items,hud_item_count); /* 1008C..10092 */
    free(tiles);
    if (!ok) return 0;
    hud_save_panel_background(screen);
    return hud_panel_animation(screen,world.panel_frame);       /* 10095 */
}

_Static_assert(sizeof(DirectionPanel)==6*sizeof(PanelControl),"1D73B draws six records");

/* DS:2458 */
static const PanelBounds direction_inset={254,162,296,193};

/* 1D741 clear_direction_panel_inset. 1B0C is the right panel sprite.
   Only panels 3 to 5 have the dark inset. */
void clear_direction_panel_inset(uint8_t *screen)
{
    if ((uint16_t)(ui.hud_items[2].sprite-3)>=3) return;
    const PanelBounds *r=&direction_inset;
    vga_fill_rect(screen,r->left,r->top,r->right,r->bottom,240);
}

/* 1D735 to 1D73E, the end of set_direction_panel after the copy. */
static int draw_direction_panel(const uint8_t *tiles,size_t size,uint8_t *screen,unsigned *pal)
{
    clear_direction_panel_inset(screen);
    return draw_panel_items(tiles,size,screen,pal,&ui.active_panel.background,6);
}

/* 1D72B set_direction_panel copies the 84-byte template to 1B8E. */
static int set_direction_panel(const uint8_t *tiles,size_t size,uint8_t *screen,
                               unsigned *pal,const DirectionPanel *panel)
{
    ui.active_panel=*panel;
    return draw_direction_panel(tiles,size,screen,pal);
}

/* 1D795. Copy four flag and sprite pairs to the panel records at
   1AE6, then draw the first three. 1D75A passes 1C36 for the room,
   1D792 1C66 for the map, 1D7AD 1C56 for the book and 1D7B2 1C46 for
   the globe. The fourth record at 1B10 is never drawn here. */
static int draw_panel_controls(const uint8_t *tiles,size_t size,uint8_t *screen,
                               unsigned *pal,const PanelState state[4])
{
    for (int i=0;i<4;++i) {
        ui.hud_items[i].flags=state[i].flags;
        ui.hud_items[i].sprite=state[i].sprite;
    }
    return draw_panel_items(tiles,size,screen,pal,ui.hud_items,3);
}

/* 1D717 select_room_panel. 1D712 installs 1CCA while 46EB shows a
   map. Otherwise 1C76, or 1D72 while 11C9 holds a flight, then 1D72B
   copies and draws it. */
static int select_room_panel(const uint8_t *tiles,size_t size,uint8_t *screen,unsigned *pal)
{
    /* 1D717 */
    if (session.display_flags)
        return set_direction_panel(tiles,size,screen,pal,&destination_panel); /* 1D712 */
    /* 1D71E */
    const DirectionPanel *panel=&ui.room_panel;
    if (world.flight&3) panel=&steering_panel;  /* 1D728 */
    return set_direction_panel(tiles,size,screen,pal,panel);
}

/* 13020. The room's exits and the palace plan are enabled in the
   template that 1D717 has copied to 1B8E. */
static void room_panel(unsigned allowed,int location)
{
    DirectionPanel *panel=&ui.active_panel;
    /* 12FFB. A named route has a blank inset. Only exploration
       enables the three manual course controls at 1D72. */
    if (world.battle || (world.flight&3)) {
        *panel=(!world.battle && !world.flight_panel_lock && world.exploration) ?
               steering_panel : empty_panel;
        return;
    }
    /* The map's 1CCA panel from 1D712 stays. */
    if (session.display_flags) return;
    *panel=ui.room_panel;
    if (!allowed || (!location && !play_in_room() && !play_actor_menu() &&
                     !play_speaking()))
        panel->centre.flags=0x20;
    else if (world.mode!=128 || world.type==0x21)
        panel->background.sprite=35;
    else {
        if (location==1) panel->background.sprite=34;
        /* 13056 updates the template as well. An exterior keeps the
           centre state of the entrance Paul has just walked through. */
        panel->centre.flags=world.location==0x100 && location!=1 ? 0x80 : 0x20;
        ui.room_panel.centre.flags=panel->centre.flags;
    }
    for (int i=0;i<4;++i)
        panel->arrows[i].flags=allowed&(1u<<i) ? 0x80 : 0x20;
}

/* 1D763. Erase both slots, then draw the portraits. 41h plus the
   signed party byte gives 40h, the blank, for an empty slot. A blank
   still has its original hit rectangle and party membership. */
static int draw_companion_icons(const uint8_t *tiles,size_t size,uint8_t *screen,unsigned *pal)
{
    PanelControl *slot=ui.companion_slots;
    slot[0].sprite=0x40;                          /* 1D766 */
    slot[1].sprite=0x40;
    if (!draw_panel_items(tiles,size,screen,pal,slot,2)) return 0;
    for (unsigned i=0;i<2;++i)                    /* 1D778 */
        slot[i].sprite=(uint16_t)((int8_t)world.companions[i]+0x41);
    return draw_panel_items(tiles,size,screen,pal,slot,2);
}

/* 1D7B7. DOS compares AH after shifting the 200 Hz counter twice.
   Even after a long stall it decrements each active counter only once. */
int hud_blink_companions(uint8_t *screen,uint16_t tick,int obscured)
{
    uint8_t phase=(uint8_t)(tick>>6);
    if (phase==runtime.companion_phase) return 0;
    runtime.companion_phase=phase;
    uint8_t *timer=ui.companion_timer;
    if (!(timer[0] || timer[1])) return 0;
    /* 1D7CF. An odd count hides the portrait for this frame. */
    uint8_t party[2]={world.companions[0],world.companions[1]};
    for (int i=0;i<2;++i)
        if (timer[i] && --timer[i]&1) world.companions[i]=0xff;
    /* 1D7F4. Only the room's left panel shows the companions. */
    int ok=0;
    if (!obscured && screen && !ui.hud_items[1].sprite) {
        size_t size;
        uint8_t *tiles=archive_load("ICONES.HSQ",&size);
        if (tiles) {
            unsigned unused[256]={0};
            ok=draw_companion_icons(tiles,size,screen,unused);
            free(tiles);
        }
    }
    world.companions[0]=party[0];                 /* 1D810 */
    world.companions[1]=party[1];
    return ok;
}

/* 19655 remove_companion_icon and 19673 insert_companion_icon tail-jump
   to 1D763 draw_companion_icons, which draws straight to the screen
   whatever view is showing. */
int hud_companion_icons(uint8_t *screen)
{
    size_t size=0;
    uint8_t *tiles=screen ? archive_load("ICONES.HSQ",&size) : NULL;
    if (!tiles) return 0;
    unsigned unused[256]={0};
    int ok=draw_companion_icons(tiles,size,screen,unused);
    free(tiles);
    return ok;
}

/* 11A34, 11A9B. Both icons use the same VGA clip rectangle. The space
   after the digits clears a cell left by a wider day. */
static int draw_clock_and_day(const uint8_t *tiles,size_t size,uint8_t *screen,unsigned *pal)
{
    if (ui.hud_items[1].sprite) return 1;
    const PanelBounds *clip=&clock_clip;
    const ClockIcon *clock=clock_positions[game_phase()];
    for (int i=0;i<2;++i) {
        int x=clock[i].x, y=clock[i].y;
        if (x && !sprite_draw_clipped(tiles,size,74+i,screen,pal,x,y,
                clip->left,clip->top,clip->right,clip->bottom)) return 0;
    }
    select_small_font();
    text_colours=0xf1fa;
    unsigned day=game_day();
    int x=11;
    if (day<100) {
        x-=2;
        if (day<10) x-=2;
    }
    print_three_digits_at(screen,x,190,day);
    draw_character(screen,' ');
    return 1;
}

/* 1B1E7. Redraw just the control at 1AF4 before the fold. */
void hud_restore_book_arrow(uint8_t *screen,unsigned *pal)
{
    size_t size;
    uint8_t *tiles=archive_load("ICONES.HSQ",&size);
    if (!tiles) return;
    draw_panel_items(tiles,size,screen,pal,ui.hud_items+1,1);
    free(tiles);
}

/* 11A0F. The left panel at 1AF4 removes the previous pair of icons.
   Copy just the 1F06 rectangle back so companion blinks survive. */
int hud_refresh_clock(uint8_t *screen,unsigned *pal)
{
    if (ui.hud_items[1].sprite) return 0;
    size_t size;
    uint8_t *tiles=archive_load("ICONES.HSQ",&size);
    if (!tiles) return -1;
    uint8_t back[64000];
    /* 1C4AA. Preserve only the clock rectangle on the work page. */
    static const PanelBounds clock_rect={6,181,30,198};
    copy_front_rectangle(back,screen,&clock_rect);
    int ok=draw_panel_item(tiles,size,back,pal,ui.hud_items+1) &&
           draw_clock_and_day(tiles,size,back,pal);
    free(tiles);
    if (!ok) return -1;
    for (int y=181;y<198;++y)
        memcpy(screen+320*y+6,back+320*y+6,24);
    return 1;
}

enum { HUD_ROOM, HUD_GLOBE, HUD_BOOK, HUD_MAP };

/* The room HUD is the base for every view. The other views draw their
   panel controls and direction panel over it, as DOS does over the HUD
   left by the room. */
static int draw_hud(uint8_t *screen,unsigned *pal,unsigned allowed,int location,int layout)
{
    /* 1B841 selects 1DC6, 1AF29 1E1A and 15A97 1CCA. */
    const DirectionPanel *panels[]={NULL,&globe_panel,&book_panel,
                                    &destination_panel};
    unsigned char *tiles;
    size_t size;
    int ok = 0;
    if (!screen || !pal)
        return 0;
    tiles = archive_load("ICONES.HSQ", &size);
    if (tiles) {
        /* The HUD reserves slot zero for black even when a portrait
           has just installed a new palette. */
        pal[0]=0;
        memset(screen + 152 * 320, 0, 48 * 320);
        /* The 1AE4 list from 1AE6 through the command rows, with the
           room pairs of 1D75A, then sprite 15 of 11797. */
        if (!draw_panel_controls(tiles,size,screen,pal,panel_states[HUD_ROOM]) ||
            !draw_panel_items(tiles,size,screen,pal,ui.hud_items+3,4) ||
            !draw_panel_items(tiles,size,screen,pal,ui.command_rows,5) ||
            !sprite_draw(tiles,size,15,screen,pal,126,148)) goto done;
        /* 14745 rewinds the centrepiece for takeoff, 147AD resets it
           for a worm. 117E6 raises it only after returning to land. */
        hud_save_panel_background(screen);
        unsigned frame=world.panel_frame<=10 ? world.panel_frame : 0;
        if (!sprite_draw(tiles,size,16+frame,screen,pal,150,137)) goto done;
        if (layout==HUD_ROOM) {
            /* 12DB1 draws 1D717 before 12EB2 reaches 12FFB. */
            if (!select_room_panel(tiles,size,screen,pal)) goto done;
            room_panel(allowed,location);
            if (!draw_direction_panel(tiles,size,screen,pal)) goto done;
        }
        if (!draw_companion_icons(tiles,size,screen,pal)) goto done;
        if (!draw_clock_and_day(tiles,size,screen,pal)) goto done;
        /* 1D7B2, 1D7AD or 1D792, then 1D72B. */
        if (layout!=HUD_ROOM &&
            (!draw_panel_controls(tiles,size,screen,pal,panel_states[layout]) ||
             !set_direction_panel(tiles,size,screen,pal,panels[layout]))) goto done;
        ok = 1;
    }
done:
    free(tiles);
    return ok;
}

int hud_book_controls(uint8_t *screen,unsigned *pal)
{
    size_t size;
    uint8_t *tiles=archive_load("ICONES.HSQ",&size);
    int ok=tiles &&
        draw_panel_controls(tiles,size,screen,pal,panel_states[HUD_BOOK]) && /* 1D7AD */
        set_direction_panel(tiles,size,screen,pal,&book_panel);            /* 1D72B */
    free(tiles);
    return ok;
}

int hud_draw(uint8_t *screen,unsigned *pal,unsigned allowed,int location)
{
    return draw_hud(screen,pal,allowed,location,world.book_enabled&1 ? HUD_BOOK : HUD_ROOM);
}

/* 1B83E draw_globe_panel_controls and 1B841. The small globe and its
   four arrows replace the companions on the left panel. */
int hud_globe(uint8_t *screen,unsigned *pal)
{
    return draw_hud(screen,pal,0,0,HUD_GLOBE);
}

/* 15A94 draw_map_panel_controls and 15A97. The globe button replaces
   the companions and the navigation panel at 1CCA the compass. */
int hud_map(uint8_t *screen,unsigned *pal)
{
    return draw_hud(screen,pal,0,0,HUD_MAP);
}

/* 14328 and 1D72B. The navigation panel at 1CCA draws its four
   arrows around a gold plaque, followed by the Atreides emblem. */
int hud_destination(uint8_t *screen,unsigned *pal)
{
    size_t size;
    if (!screen || !pal) return 0;
    uint8_t *tiles=archive_load("ICONES.HSQ",&size);
    if (!tiles) return 0;
    int ok=set_direction_panel(tiles,size,screen,pal,&destination_panel);
    free(tiles);
    return ok;
}

/* 10EF1 and 1D72B: set_direction_panel(1D1E), the blank panel, which
   12FFB also shows while 11CA holds the flight. */
int hud_blank_panel(uint8_t *screen,unsigned *pal)
{
    size_t size;
    if (!screen || !pal) return 0;
    uint8_t *tiles=archive_load("ICONES.HSQ",&size);
    if (!tiles) return 0;
    int ok=set_direction_panel(tiles,size,screen,pal,&empty_panel);
    free(tiles);
    return ok;
}

/* 15B6E. Four outlines (1C560) around the inclusive rectangle at SI,
   each one pixel further out, the ink falling by 2 from AL. */
static void draw_bevel(uint8_t *screen,int left,int top,int right,int bottom,uint8_t ink)
{
    for (int i=0;i<4;++i) {
        --left;                                                   /* 15B7E */
        --top;
        PanelRect r={(int16_t)left,(int16_t)top,(int16_t)(right+1),(int16_t)(bottom+1),ink,0};
        outline_panel_rectangle(screen,&r);                       /* 15B80 */
        ++right;                                                  /* 15B85 */
        ++bottom;
        ink=(uint8_t)(ink-2);
    }
}

/* 1127C. Gurney (id 4) is away from stage 15h to 1Fh. */
static int actor_absent(uint8_t id)
{
    return id==4 && world.stage>=0x15 && world.stage<0x20;
}

/* 119DF draw_plan_dots. CL dots of sprite 2, at most five, four pixels
   apart from DX. */
static int draw_plan_dots(uint8_t *screen,unsigned *pal,const uint8_t *plan,size_t size,
                          int x,int y,unsigned count)
{
    int ok=1;
    if (!count) return ok;                                        /* 119E1 */
    if (count>5) count=5;                                         /* 119E5 */
    for (;count;--count,x+=4)                                     /* 119EC, 119F4 */
        if (!sprite_draw(plan,size,2,screen,pal,x,y)) ok=0;       /* 119F0 */
    return ok;
}

/* 11948. Counters at SP: twelve occupants by room, twelve followers
   (flag 40h) and twelve for Paul's room. Room 0 leaves BX at FFh: the
   port drops counts outside the 24h bytes. Rooms 2..12 get up to five
   dots per row and Paul's mark, offset from 120D by the pairs at 1426. */
static int draw_plan_occupants(uint8_t *screen,unsigned *pal,const uint8_t *plan,size_t size)
{
    uint8_t count[0x24]={0};
    for (unsigned i=0;i<16;++i) {                                 /* 1195B */
        const Actor *a=&world.actors[i];
        if (a->site!=world.site || actor_absent(a->id)) continue;  /* 11962 */
        unsigned at=(uint8_t)(a->room-1);                          /* 1196F */
        if (a->flags&0x40) at+=12;                                 /* 11975 */
        if (at<sizeof count) ++count[at];
    }
    if (world.room<=12) ++count[(uint8_t)(world.room+0x17)];       /* 11985 */
    int ok=1;
    for (int i=1;i<12;++i) {                                      /* 11995 */
        int x=world.palace_overlays[0].x+palace_markers[i-1].x+3;  /* 1199C */
        int y=world.palace_overlays[0].y+palace_markers[i-1].y+2;
        for (int group=0;group<2;++group)                          /* 119B7, 119C0 */
            if (!draw_plan_dots(screen,pal,plan,size,x,y+7*group,count[i+12*group])) ok=0;
        if (count[i+24] && !sprite_draw(plan,size,1,screen,pal,x+9,y+3)) ok=0; /* 119C9 */
    }
    return ok;
}

/* 1190F..11933. Draw the plan on the right half of the room:
   38DD fills 143C (160,0 to 320,116) with F1h, 15B6E bevels 1444 with
   F7h, 1C21B draws the sprite list 120B. The three rows of counters
   represent occupants, companions and Paul. */
int hud_plan(unsigned char *screen,unsigned int *pal)
{
    size_t size;
    uint8_t *plan=archive_load("PALPLAN.HSQ",&size);
    if (!plan) return 0;
    for (int y=0;y<116;++y) memset(screen+320*y+160,0xf1,160);    /* 1191B */
    draw_bevel(screen,164,4,316,112,0xf7);                        /* 11924 */
    int ok=1;
    for (unsigned i=0;i<4;++i) {                                  /* 11930 */
        const SpritePlacement *overlay=&world.palace_overlays[i];
        if (overlay->sprite==0xffff) break;
        if (!sprite_draw(plan,size,overlay->sprite,screen,pal,overlay->x,overlay->y)) ok=0;
    }
    if (ok) ok=draw_plan_occupants(screen,pal,plan,size);        /* 11933 */
    free(plan);
    return ok;
}

/* DS:2945 */
static const PanelRect pause_panel={92,159,228,200,0xfe,0xf1};

/* 1DEAC..1DED3, drawn on the front buffer. The waits for the key's
   release and the resuming key are dispatch.c pause_game's. */
void draw_pause_notice(uint8_t *screen)
{
    fill_bordered_panel(screen,&pause_panel);
    select_large_font();
    draw_text_at(screen,0x115,130,169,0xf1fe);
    select_small_font();
    draw_text_at(screen,0x116,96,184,0xf1f7);
}

/* 1D6DC. Both side edges and the top edge are excluded. The bottom
   edge belongs to this item even if the next one starts there. */
static int inside_control(const PanelControl *control,int x,int y)
{
    const PanelBounds *r=&control->bounds;
    return x>r->left && x<r->right && y>r->top && y<=r->bottom;
}

/* Port: the current sample owns 2582. Coordinate queries made outside
   the loop (including a paint before the first sample) need 1DC6A. */
unsigned hud_cursor_shape(int x,int y)
{
    if (runtime.cursor_offset && x==runtime.cursor_x && y==runtime.cursor_y)
        return (unsigned)(runtime.cursor_offset-CURSOR_SHAPES_BASE)/sizeof(CursorShape);
    return choose_cursor_shape(x,y);
}

/* 1D694 get_cursor_arrow. While the cursor (2582) is one of the four
   scroll arrows, the press belongs to entry 1..4 of the active panel,
   up, right, down and left, wherever the pointer is. */
static const PanelControl *get_cursor_arrow(int x,int y)
{
    unsigned shape=hud_cursor_shape(x,y);
    return shape>=2 && shape<=5 ? &ui.active_panel.arrows[shape-2] : NULL;
}

/* DS:1AE6 + 0Eh * i for the items 1D6B7 scans. */
enum { PANEL_ITEMS=0x1ae6, PANEL_ITEM_SIZE=14, PANEL_ITEM_COUNT=24 };

PanelControl *hud_panel_item(uint16_t offset)
{
    unsigned i=(unsigned)(offset-PANEL_ITEMS)/PANEL_ITEM_SIZE;
    if (offset<PANEL_ITEMS || (offset-PANEL_ITEMS)%PANEL_ITEM_SIZE || i>=PANEL_ITEM_COUNT) return NULL;
    return &ui.panel_items[i];
}

static uint16_t panel_item_offset(const PanelControl *item)
{
    return (uint16_t)(PANEL_ITEMS+PANEL_ITEM_SIZE*(item-ui.panel_items));
}

/* 1D6B7 hit_test_panel. 1D694 first: an arrow cursor owns the press.
   Otherwise the [1AE4] items from 1AE6, less the five that follow the
   mixer's (when [2570] is 1AD6), or only the five command rows while
   46D9 shows the defeat. Bit 7 of the flag byte enables an item. The
   result is the DS offset that 1D8DA compares and DC5C/DC60 hold; 0 is
   carry clear. */
uint16_t hit_test_panel(int x,int y)
{
    const PanelControl *arrow=get_cursor_arrow(x,y);
    if (arrow) return panel_item_offset(arrow);
    unsigned first=0, count=hud_item_count;
    if (ui.input_handlers==0x1ad6) count-=5;
    if (session.defeat) {
        count=5;
        first=(unsigned)(ui.command_rows-ui.panel_items);
    }
    for (unsigned i=first;i<first+count && i<PANEL_ITEM_COUNT;++i) {
        const PanelControl *item=&ui.panel_items[i];
        if ((item->flags&0x80) && inside_control(item,x,y)) return panel_item_offset(item);
    }
    return 0;
}

/* The handler [di+0C] that 1D93E calls for the item under the pointer. */
uint16_t hud_control_handler(int x,int y)
{
    const PanelControl *control=hud_panel_item(hit_test_panel(x,y));
    return control ? control->handler : 0;
}

static int redraw_button(uint8_t *screen,const PanelControl *button,int down)
{
    if (!screen) return 0;
    size_t size;
    uint8_t *tiles=archive_load("ICONES.HSQ",&size);
    if (!tiles) return 0;
    PanelControl image=*button;
    if (down) ++image.sprite;
    unsigned unused[256]={0};
    int ok=draw_panel_item(tiles,size,screen,unused,&image);
    free(tiles);
    return ok;
}

/* 1D918 stores the item in DC60 and 1D65A redraws it pressed when its
   flags have 2000h; the stock tables never set that bit. A 4000h item
   becomes DC5C, the repeat item, and DC5E the time of its fire. */
int hud_press_control(uint8_t *screen,int x,int y,uint16_t tick)
{
    uint16_t offset=hit_test_panel(x,y);
    const PanelControl *button=hud_panel_item(offset);
    runtime.pressed_item=runtime.repeat_item=0;
    if (!button) return 0;
    runtime.pressed_item=offset;
    int result=0;
    if (button->flags&0x4000) {
        runtime.repeat_item=offset;
        runtime.repeat_time=tick;
        result=HUD_REPEAT;
    }
    if ((button->flags&0x2000) && redraw_button(screen,button,1)) result|=HUD_PRESSED;
    return result;
}

/* 1D8DA. Recheck the pointer after 32h ticks; only a fire re-arms
   (1D935), so a drag back over the item repeats at once. The 4000h test
   is a port guard for a panel that changed under the held button. */
int hud_repeat_control(int x,int y,uint16_t tick)
{
    const PanelControl *repeating=hud_panel_item(runtime.repeat_item);
    if (!repeating || (uint16_t)(tick-runtime.repeat_time)<50) return -1;
    if (!(repeating->flags&0x4000)) {
        runtime.repeat_item=0;
        return -1;
    }
    if (hit_test_panel(x,y)!=runtime.repeat_item) return -1;
    for (int i=0;i<4;++i)
        if (repeating==&ui.active_panel.arrows[i]) {
            runtime.repeat_time=tick;
            return i;
        }
    return -1;
}

/* 1D944 clears DC5C. The CD code never calls 1D677, which would draw
   the DC60 item's ordinary sprite; the port does it for a 2000h item. */
int hud_release_control(uint8_t *screen)
{
    const PanelControl *button=hud_panel_item(runtime.pressed_item);
    runtime.pressed_item=runtime.repeat_item=0;
    return button && (button->flags&0x2000) && redraw_button(screen,button,0);
}

static int direction_at(const DirectionPanel *panel,int x,int y)
{
    for (int i=0;i<4;++i)
        if (inside_control(&panel->arrows[i],x,y))
            return i;
    return -1;
}

/* 1E1A. The two small page buttons overlap the large exit area. */
int book_control_at(int x,int y)
{
    int key=direction_at(&book_panel,x,y);
    if (key<3) return key;
    return inside_control(&book_panel.centre,x,y) ? 2 : -1;
}

int arrow_at(int x,int y)
{
    return direction_at(&ui.room_panel,x,y);
}

int plan_at(int x,int y)
{
    return inside_control(&ui.room_panel.centre,x,y);
}

int flight_control_at(int x,int y)
{
    for (int i=0;i<3;++i) {
        const PanelControl *item=&ui.active_panel.arrows[i];
        if ((item->flags&128) && inside_control(item,x,y)) return i;
    }
    return -1;
}

int globe_control_at(int x,int y)
{
    const DirectionPanel *p=&globe_panel;
    if (inside_control(&p->centre,x,y)) return 4;
    if (inside_control(&p->background,x,y)) return 5;
    return direction_at(p,x,y);
}

int destination_control_at(int x,int y)
{
    const DirectionPanel *panel=&destination_panel;
    if (inside_control(&panel->background,x,y)) return 4;
    return direction_at(panel,x,y);
}

/* The upper separator is excluded. Each bottom separator belongs
   to the command above it. */
static int row_at(int y)
{
    return y>159 && y<=199 ? (y-160)/8 : -1;
}

int command_row(int x,int y)
{
    for (int i=0;i<5;++i)
        if (inside_control(&ui.command_rows[i],x,y)) return i;
    return -1;
}

/* 19285. Use the same target for the cursor, command bar and click. */
unsigned room_command(int x,int y)
{
    if (!play_in_room() || world.flight) return 0;
    unsigned cmd=actor_command(x,y);
    /* 1D90A boards through 19285's rectangle at 472D only; the wing
       pixels play_aircraft adds do not reach 142E9. */
    unsigned cx;
    if (!cmd && pick_room_actor_or_aircraft(x,y,&cx) && cx==0x2f && play_aircraft(x,y))
        cmd=167;
    return cmd;
}

/* 1D593. In the local actor menu the unobscured viewport points to
   Leave. Only the current speaker's companion icon points to Talk. */
unsigned conversation_hover(int x,int y)
{
    const PanelBounds *r=&ui.viewport.bounds;
    if (x>r->left && x<r->right && y>r->top && y<r->bottom) return 148;
    if (y<152) return 0;
    unsigned cmd=actor_command(x,y);
    return speaker>=0 && cmd==120u+(unsigned)speaker ? 149 : cmd;
}

/* 1D50F, 1D4D6. Exchange FA and F3 in the display copy only. */
void highlight_command(unsigned *pixels,int x,int y,unsigned cmd)
{
    /* 1D5B1 includes the left edge for hovering only. */
    int row=x>=92 && x<228 ? row_at(y) : -1;
    /* 1D54C maps the prospector's slot even before 130FE gives it
       a named menu entry at stage five. Clicking still uses the slot. */
    if (play_in_room() && cmd>=135 && cmd<=142 && cmd-134==session.prospector_slot)
        cmd=143;
    if (cmd)
        for (int i=0;i<5;++i)
            if (menu[i]==cmd) { row=i; break; }
    if (row<0 || (!menu[row] && !book_shown())) return;
    if (menu[row]&(COMMAND_DISABLED|COMMAND_SELECTED)) return;
    for (int j=160+8*row;j<167+8*row;++j)
        for (int k=320*j+93;k<320*j+227;++k) {
            if (page[k]==250) pixels[k]=palette[243];
            else if (page[k]==243) pixels[k]=palette[250];
        }
}
