#ifndef DUNE_MAP_H
#define DUNE_MAP_H

#include <stdint.h>
#include <stddef.h>
#include "world.h"

/* Marker callbacks take troop IDs. Location changes take a DS offset. */
void remove_troop_marker(unsigned id);
void refresh_troop_marker(unsigned id);
void spawn_troop_marker(unsigned id);
void move_troop_marker(unsigned id);
void invalidate_map_location(unsigned site);

/* IDs are one-based indices in the 28-byte location table. */
int map_draw(uint8_t *screen, unsigned int *palette, int selected);
void map_terrain(uint8_t *screen,uint16_t longitude,int latitude0);
int map_vegetation(uint8_t *page,unsigned *pal,const uint8_t *sheet,size_t size,
                   uint16_t longitude,int latitude0);
void map_instructions(uint8_t *page);
/* 15A37 displays the instructions only after the map dissolve. */
const uint8_t *map_unobscured_page(void);
void map_instruction_panel(uint8_t *page);
/* Overview rows cover signed latitudes -87 through 87. */
void map_terrain_row(uint8_t *out,int longitude,int y,int columns);
/* 180DF. Draws the prompt and opens the dispatch inset through 1541F. */
int show_march_prompt(uint8_t *page,unsigned *pal,unsigned id,int selected);
/* 1541F and 1542F for the dispatch inset. 1542F keeps the centre. */
int center_overview_on_detail_map(uint8_t *page,unsigned *pal);
int redraw_region_overview(uint8_t *page,unsigned *pal);
int open_region_overview(uint8_t *page,unsigned *pal,int overlay);
int close_region_overview(uint8_t *page);
int map_outline_report(uint8_t *page);
int test_dispatch_overview(void);
void restore_map_input(void);
/* 18831. Moves the overview centre (returns 1) while the inset is open,
   otherwise the detail centre in 197C and 197E (returns 0). */
int scroll_strategy_map(uint8_t *page,int direction);
/* 15B5D. Stores the player's position in 197C and 197E. */
void center_map_on_player(void);
/* 15B55. Stores a location's position in 197C and 197E. */
void center_map_on_location(int site);
void map_route(uint8_t *screen, int selected, unsigned id);
/* 181EC clicks return a site, 0, or one of these. A legend click has
   already toggled the overlay; the caller redraws. */
enum { MAP_DISPATCH_CANCEL=-1, MAP_DISPATCH_LEGEND=-2 };
int map_dispatch_click(int x,int y);
int map_dispatch_hover(uint8_t *page,unsigned *pal,int x,int y);
int map_next(int selected, int step);
void map_mark_player(uint8_t *screen,int selected);
int map_pick(int x, int y);
/* DC58. Views pass one of the settings rectangles; the map keeps its own. */
int point_inside_panel_rectangle(const PanelBounds *r,int x,int y);
void clear_cursor_rectangle(void);
void set_cursor_rectangle(const PanelBounds *r);
unsigned choose_cursor_shape(int x,int y);
int map_overview_legend_at(int x,int y);
/* 15C7C. The click falls inside the inset rectangle 4710. */
int map_in_overview(int x,int y);
/* The caller owns mouse capture and redraw after a move. */
enum { OVERVIEW_NONE, OVERVIEW_HANDLED, OVERVIEW_MOVED, OVERVIEW_CLOSE };
int map_overview_press(int x,int y);
int map_overview_move(int x,int y);
int map_overview_release(void);
/* Overlay 0 detail, 1 spice, 2 troop occupation. */
int map_strategy_at(uint8_t *page,unsigned *pal,uint16_t lon,int lat,int selected,
                    int overlay,unsigned commands[5]);
int map_strategy(uint8_t *screen, unsigned *palette, int selected, int overlay,
                 unsigned commands[5]);
int map_contact(int site);
int map_troop_contact(unsigned troop_id);
int map_troop_in_range(unsigned id);
unsigned map_next_troop(unsigned after);
int map_focus_troop(uint8_t *page,unsigned *palette,unsigned id);
/* 1697C add_troop_focus_ring. */
int map_add_focus_ring(unsigned id);
/* 169A3. */
void remove_troop_focus_ring(void);
int map_prospectors(void);
/* 1878C. page may be NULL to only fill the commands. */
void configure_strategy_map_commands(unsigned commands[5]);
unsigned map_place_voice(unsigned place);
int map_dialogue(uint8_t *page,unsigned *palette,unsigned place,unsigned caption_mode);
int map_tick(uint8_t *page,unsigned *palette,unsigned elapsed_ms);
/* 15AEA..15B02, the tail of 15ADF leave_strategy_map: 3CBE, A5C0, DBE0,
   DBE2, 1954, 2786=C827 and 1DA5F remove_timed_callback(16B34). */
void map_leave_strategy_map(void);
/* 15C03. The hover handler of the strategy map. */
int check_map_instructions_and_inset(uint8_t *page,unsigned *palette,int x,int y);
int map_focus_at(uint8_t *page,unsigned *palette,int x,int y);
unsigned map_focused_troop(void);
int map_chief_report(uint8_t *page,unsigned *palette,unsigned troop,const char *report,unsigned voice,unsigned section);
int map_open_troop_report(uint8_t *page,unsigned *palette,unsigned troop,unsigned voice,unsigned section);
void map_report_phrase(uint8_t *page,int kept,const char *report);
/* 17B58, the report panel half: drop DBE0 and redraw the map under it. */
int end_troop_contact(uint8_t *page);
void map_drop_report_panel(void);
int map_report_tick(uint8_t *page,unsigned elapsed_ms);
int map_chief_step(uint8_t *page,unsigned *palette);
/* Opcodes 0E and 10 of a story scene in the open report panel. */
int map_scene_march_prompt(uint8_t *page,unsigned *pal,uint16_t phrase);
int map_scene_report(uint8_t *page);
/* 18B11 in rect 2244 while 46EB is set. */
int map_phrase(uint8_t *page,unsigned *pal,const char *s);
/* The top of rect 18E9 after the last 179EE. */
int map_report_top(void);
unsigned map_troop_at(int x,int y);
int map_equipment(uint8_t *page,unsigned *palette,unsigned troop,const char *report);
/* 17D0C, and the panel tests of 17E97 and 17EB8. */
int draw_report_gear(uint8_t *page,unsigned *pal);
void position_equipment_panels(void);
int show_equipment_inventory(uint8_t *page,unsigned *palette);
void map_equipment_layout(PanelBounds panels[2],uint16_t columns[2][7][2]);
int map_carried_column(int x,int y);
int map_stored_column(int x,int y);
/* 17D68, the panel half: drop DBE2 and redraw the map under rect 1940. */
int map_close_equipment(uint8_t *page);
enum { REPORT_STEP_MS=3*5, REPORT_DURATION=32*REPORT_STEP_MS };
const uint8_t *map_report_frame(unsigned elapsed,int closing);
const uint8_t *map_popup_frame(void);
/* 1554A, transition 6 as the inset opens; map_tick also counts it down. */
const uint8_t *map_inset_zoom_frame(void);
int map_inset_zoom_tick(unsigned elapsed_ms);
unsigned map_summary_troop(void);
int map_in_summary(int x,int y);
/* DBE0 pointing at rect 18E9, the open chief report. */
int map_in_report(int x,int y);
/* 1C13B selects ONMAP (resource 25h) through 1C13E. */
void select_onmap_sheet(void);
int map_summary(uint8_t *page,unsigned *pal,unsigned id);
void map_hide_popup(uint8_t *page);
int dismiss_map_instructions(uint8_t *page);
int dismiss_troop_summary(uint8_t *page);
/* 46F8, the site of the open popup, and rect 1668 around it. */
int map_site_popup(void);
int map_in_site_popup(int x,int y);
int close_site_popup(uint8_t *page);
/* 15FB0. 0 on failure, 1 for details only, 2 with menu 20DA or 20E6. */
int open_map_site_menu(uint8_t *page,unsigned *palette,int id,unsigned commands[5]);
int redraw_site_popup(uint8_t *page,unsigned *palette,int id);

#endif

