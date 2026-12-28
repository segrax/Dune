#include "mixer.h"
#include "archive.h"
#include "game.h"
#include "init.h"
#include "music.h"
#include "speech.h"
#include "sprite.h"
#include "state.h"
#include "text.h"
#include <stdlib.h>

/* 1A0F1 and 18888. Some reports have to display variable text even
   with subtitles off. This override lasts for the line's first section
   only: DOS sets 28E7 at 1A0FE, draws the section at 19FF7 and 1A0E9
   puts 28E8 back in 1A03F, so 194DD's later sections (188D2, then 194EE
   1A03F) are drawn in the restored mode. The port draws after the scan
   (check_phrase_balloon_override and restore_caption_mode), so the drawn
   section asks here. */
unsigned mixer_caption_mode(unsigned offset,unsigned section)
{
    unsigned mode=ui.captions;
    if (mode==MIXER_NO_SUBTITLES && (!section || session.defeat) &&
        (session.defeat || (offset>=2*dialogue.count && offset<dialogue.size &&
                        dialogue.size-offset>=4 && (script_data[offset+2]&16))))
        return MIXER_BALLOONS;
    return mode;
}

/* 1D6FE. The four panel edges are excluded. */
static int inside(PanelBounds rect,int x,int y)
{
    return x>rect.left && x<rect.right && y>rect.top && y<rect.bottom;
}

static unsigned capabilities[2]={MIXER_DEVICE|MIXER_GAIN|MIXER_PAN,
                                  MIXER_DEVICE|MIXER_GAIN|MIXER_PAN};

void mixer_devices(unsigned speech,unsigned music)
{
    capabilities[0]=speech;
    capabilities[1]=music;
}

/* 1AE2F test_voice_device, low bit of DBC8. */
int mixer_has_voice(void)
{
    return !!(capabilities[0]&MIXER_DEVICE);
}

/* 1A637 and 1A650. The drivers consume these settings at the next
   PCM submission or music tick. Preserve pan even without gain. */
void set_speech_volume(void)
{
    if (!(capabilities[0]&MIXER_GAIN)) ui.volume[0].level=255;
    speech_driver()->volume(ui.volume[0].level,ui.pan[0].level);  /* 39A5 */
}

/* Port: the DBC8 byte of the speech (0) or music (1) driver. */
unsigned mixer_device_bits(int music)
{
    return capabilities[music!=0];
}

/* 1A650. The driver takes the level, at least 4, and the pan. */
void set_music_volume(void)
{
    if (!(capabilities[1]&MIXER_GAIN))
        ui.volume[1].level=ui.volume[2].level=255;
    uint8_t level=ui.volume[1].level;
    if (level<4) level=4;
    music_driver()->volume(level,ui.pan[1].level);  /* 3985 */
}

/* 1ADF8. DBCD keeps its value until the next driver tick. */
static void fade_music(uint16_t duration,uint8_t level,uint8_t pan)
{
    if (level<4) level=4;
    music_driver()->fade(duration,level,pan);       /* 397D */
}

/* 1ADE0. */
void lower_music_for_speech(void)
{
    fade_music(100,ui.volume[2].level,ui.pan[2].level);
}

/* 1ADED. */
void restore_music_volume(void)
{
    fade_music(400,ui.volume[1].level,ui.pan[1].level);
}

/* 10083, 1CFA0. Run once after the prologue. The original sets both
   caption bytes for language slots zero and three on a voice device. */
void mixer_default_captions(void)
{
    if (mixer_has_voice() && (runtime.language==0 || runtime.language==3))
        ui.captions=ui.saved_captions=MIXER_NO_SUBTITLES;
}

/* 1AE28. Presence is independent of the music on/off setting. */
int mixer_has_music(void)
{
    return !!(capabilities[1]&MIXER_DEVICE);
}

/* 1A502. 1A521 enables the handle on each draw. 1A4C6 can
   disable it after the panel is drawn if the driver lacks gain. */
static int draw_volume_slider(const uint8_t *art,size_t size,MixerControl *slider)
{
    int x=mixer_bounds.left+slider->x, y=mixer_bounds.top;
    if (!sprite_draw(art,size,1,page,palette,x,y+34)) return 0;
    slider->enabled=1;                              /* 1A521 */
    slider->y=(uint16_t)(34+((uint8_t)~slider->level>>2)); /* 1A524..1A533 */
    return sprite_draw(art,size,2,page,palette,x,y+slider->y);
}

/* 1A4C6. Speech has one slider. Music and its lowered level during
   speech share a device and a single gain-capability test. */
static int draw_volume_sliders(const uint8_t *art,size_t size)
{
    if (capabilities[0]&MIXER_DEVICE) {
        if (!draw_volume_slider(art,size,&ui.volume[0])) return 0;
        if (!(capabilities[0]&MIXER_GAIN)) ui.volume[0].enabled=0;
    } else ui.volume[0].enabled=0; /* Port: a removed device must not leave a live handle. */
    if (capabilities[1]&MIXER_DEVICE) {
        if (!draw_volume_slider(art,size,&ui.volume[1])) return 0;
        if (!draw_volume_slider(art,size,&ui.volume[2])) return 0;
        if (capabilities[1]&MIXER_GAIN) return 1;
    }
    ui.volume[1].enabled=ui.volume[2].enabled=0;
    return 1;
}

/* 1A49C draw_balance_knob: sprite 3 plus a tenth of the pan. */
static int draw_balance_knob(const uint8_t *art,size_t size,const MixerControl *knob)
{
    return sprite_draw(art,size,3+knob->level/10,page,palette,
                       mixer_bounds.left+knob->x,mixer_bounds.top+knob->y);
}

/* 1A47D. DBC8 has a pan bit for speech and another for both music knobs. */
static int draw_balance_knobs(const uint8_t *art,size_t size)
{
    for (int i=0;i<3;++i) {
        MixerControl *knob=&ui.pan[i];
        knob->enabled=!!(capabilities[i!=0]&MIXER_PAN);
        if (knob->enabled && !draw_balance_knob(art,size,knob)) return 0;
    }
    return 1;
}

/* 1A3F9..1A420 of 1A3F0. */
int mixer_draw(void)
{
    size_t size;
    uint8_t *art=archive_load("MIXR.HSQ",&size);
    if (!art) return 0;
    int x=mixer_bounds.left,y=mixer_bounds.top;
    int ok=sprite_draw(art,size,0,page,palette,x,y) &&
           draw_volume_sliders(art,size) && draw_balance_knobs(art,size);
    for (int i=0;i<2 && ok;++i) {
        int id=i ? 8+ui.captions : runtime.language;
        ok=id<=10 && sprite_draw(art,size,28+2*id,page,palette,x+language_bounds.left,
                                  y+language_bounds.top+7*language_order[id]);
    }
    free(art);
    return ok;
}

/* 1A594, 1A672, 1A69F. Faders take precedence. Only the five
   handle rows respond, even though the track is 64 pixels tall. */
enum { NO_CONTROL, VOLUME_SLIDER, BALANCE_KNOB };
static MixerControl *control_at(int x,int y)
{
    for (int type=VOLUME_SLIDER;type<=BALANCE_KNOB;++type) {
        int slider=type==VOLUME_SLIDER;
        MixerControl *control=slider ? ui.volume : ui.pan;
        for (int i=0;i<3;++i,++control) {
            if (control->enabled && (unsigned)(x-control->x)<(slider ? 22u : 13u) &&
                (unsigned)(y-control->y)<(slider ? 5u : 11u)) {
                ui.mixer_control=(uint8_t)type;
                return control;
            }
        }
    }
    ui.mixer_control=NO_CONTROL;
    return NULL;
}

/* 1A5DF. DOS tests the current column and the previous row. Movement
   around the knob centre contributes a signed step of ten per poll; the
   caller (1D8D4) only drags on motion. Only the moved control is
   redrawn (1A616 draw_balance_knob, 1A634 draw_volume_slider). */
int mixer_drag(int x,int y,int dx,int dy)
{
    x-=mixer_bounds.left;
    y-=mixer_bounds.top+dy;
    MixerControl *control=control_at(x,y);                /* 1A5E4 */
    if (!control) return 0;
    if (ui.mixer_control==VOLUME_SLIDER) {
        int top=control->y+dy;
        if (!dy || top<34 || top>=98) return 0;           /* 1A61A */
        control->level=(uint8_t)(255-4*(top-34));
    } else {
        if (x-control->x<6) dy=-dy;                       /* 1A5F5 */
        if (y-control->y>=5) dx=-dx;
        int level=control->level+(dx+dy<0 ? -10 : 10);
        if (level<0 || level>240) return 0;               /* 1A60D */
        control->level=(uint8_t)level;
    }
    size_t size;
    uint8_t *art=archive_load("MIXR.HSQ",&size);
    if (art) {
        if (ui.mixer_control==VOLUME_SLIDER) draw_volume_slider(art,size,control);
        else draw_balance_knob(art,size,control);
        free(art);
    }
    return 1;
}

/* 1A576. Row order is different from language file order. Only a new
   language or a speech mode row redraws the panel (1A5DB, MIXER_REDRAW);
   the same language, row 7, a fader press and a preview without a voice
   device leave the screen as it is. */
int mixer_click(int x,int y)
{
    if (!inside(mixer_bounds,x,y)) return MIXER_OUTSIDE;
    x-=mixer_bounds.left;
    y-=mixer_bounds.top;
    /* 1A553. A missing speech device leaves the panel active. Neither
       preview nor language selection changes the active control byte. */
    if (inside(preview_bounds,x,y))
        return (capabilities[0]&MIXER_DEVICE) ? MIXER_PREVIEW : MIXER_HELD;
    if (inside(language_bounds,x,y)) {
        unsigned id=language_rows[(y-language_bounds.top)/7];
        if (id<7) {                                        /* 1A5BD */
            if (id==runtime.language || !text_language(id)) return MIXER_HELD; /* 1A5CE */
            ui.captions&=0xfd;                       /* 1A5D0 */
            runtime.language=(uint8_t)id;
            return MIXER_REDRAW;
        }
        if (id==7) return MIXER_HELD;                      /* 1A5C1 */
        ui.captions=(uint8_t)(id-8);                 /* 1A5C3 */
        return MIXER_REDRAW;
    }
    control_at(x,y);                                       /* 1A594 */
    return MIXER_HELD;
}

/* DNSBP:006A and DNADP:020B have identical code. Each side goes through
   an 8-bit division, then multiplication, before packing the nibbles. */
uint8_t mixer_gain(uint8_t level,uint8_t pan)
{
    unsigned gain=level>>3;
    unsigned right=pan<120 ? pan : 120;
    unsigned left=(uint8_t)(240-pan);
    if (left>120) left=120;
    left=(left*256/240)*gain/256;
    right=(right*256/240)*gain/256;
    return (uint8_t)((left<<4)|right);
}

/* DNADP:025B. ROL at 0397 takes the high bit first. */
void mixer_fade(MixerFade *fade,uint8_t target,unsigned duration)
{
    fade->target=target;
    fade->pattern=duration<96 ? 0xffff : duration<192 ? 0xaaaa :
                  duration<384 ? 0x8888 : duration<768 ? 0x8080 : 0x8000;
}

/* DNADP:0397 and DNMID:0233 rotate the pattern on every tick and step
   on the carry. */
int mixer_fade_due(MixerFade *fade)
{
    unsigned carry=fade->pattern>>15;
    fade->pattern=(uint16_t)((fade->pattern<<1)|carry);
    return (int)carry;
}

/* Within DNADP:082D. Each side moves one level towards its own destination. */
void mixer_step_gain(MixerFade *fade)
{
    int left=fade->current>>4, right=fade->current&15;
    int l=fade->target>>4, r=fade->target&15;
    left+=(left<l)-(left>l);
    right+=(right<r)-(right>r);
    fade->current=(uint8_t)((left<<4)|right);
}

/* Within DNMID:03D7. An eight-bit master volume and a three-unit step. */
void mixer_step_level(MixerFade *fade)
{
    int delta=fade->current-fade->target;
    fade->current=(uint8_t)(fade->current-(delta<-3 ? -3 : delta>3 ? 3 : delta));
}

/* DNADP:082D and DNMID:03D7. The next eligible tick after arrival
   clears the active fade. */
static int fade_due(MixerFade *fade)
{
    if (!mixer_fade_due(fade)) return 0;
    if (fade->current==fade->target) {
        fade->pattern=1;
        return 0;
    }
    return 1;
}

void mixer_step(MixerFade *fade)
{
    if (fade_due(fade)) mixer_step_gain(fade);
}

int mixer_midi_step(MixerFade *fade)
{
    if (!fade_due(fade)) return 0;
    mixer_step_level(fade);
    return 1;
}

/* Linear PCM scaling from the Sound Blaster mixer register. */
void mixer_pcm(unsigned char *dst,const unsigned char *src,unsigned length,int channel)
{
    if (!channel) set_speech_volume();
    unsigned gain=mixer_gain(ui.volume[channel].level,ui.pan[channel].level);
    int left=gain>>4, right=gain&15;
    for (unsigned i=0;i<length;++i) {
        int sample=src[i]-128;
        dst[2*i]=(uint8_t)(128+sample*left/15);
        dst[2*i+1]=(uint8_t)(128+sample*right/15);
    }
}

