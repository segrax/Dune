#ifndef DUNE_MAP_ZOOM_WIN_H
#define DUNE_MAP_ZOOM_WIN_H

/* Port: enhancement, enhance.h. The mouse wheel zooms the strategy map's
   picture on the window, around the pointer, from the whole planet to 4x.
   The frame ring and the HUD centrepiece stay fixed at 1x; the content
   inside is drawn whole from map_wide.h (terrain, sites, troops), with the
   page's panels (inset, popup, instructions) and its transitions laid
   over it. A right or middle drag pans: zoomed in it moves the view, at
   1x and below it moves the detail centre through the scroll's redraw
   (play_map_recentre); a right press that does not drag reaches the game
   on release. The cursor-block arrow keys pan the same way (the keypad
   and Ctrl+arrows stay DOS pointer keys). Below 1x a left click beyond
   the page's map recentres there. The game state is only read, and the
   pointer reaches the game in the map's 1x coordinates. The destination
   picker's map (the ornithopter's or the worm's) zooms the same way, with
   its own zoom and view, its frame and cockpit at 1x (flight_wide_marks,
   play_destination_recentre). A troop's report stays over the zoomed
   map at 1x; the dispatch inset of a send (the prospector's route map)
   zooms and pans the same way too, over the strategy map as zoomed
   (map_wide_regions, map_wide_inset_marks, play_inset_recentre).
   Elsewhere the zoom is 1x again. A left drag over the strategy map
   boxes a group of the player's troops, ringed while it lasts; a left
   click on a site then sends each of them there through the game's own
   send (play_group_move). Esc, a right click, leaving the map or F2
   clears it. */

/* Before the window's own handling of MESSAGE. Takes the wheel, the
   drags, the arrow keys it pans with and its timer ticks (returns 1),
   and moves a mouse message's client point in *PARAM to where the 1x
   picture shows the map pixel under the pointer. */
int map_zoom_message(HWND window, RECT view, UINT message, WPARAM key, LPARAM *param);
/* input_position: the map pixel under client point P, if zoomed. */
int map_zoom_point(RECT view, POINT p, int *x, int *y);
/* A paint: whether it zooms (PRESENTABLE: the page is the map's), then
   the cursor at game X,Y in SHAPE, then the picture itself in the
   paint's DAC colours. */
int map_zoom_begin(int presentable);
void map_zoom_cursor(HWND window, RECT view, int x, int y, unsigned shape);
int map_zoom_present(HDC dc, RECT view, const unsigned *pixels, const unsigned *dac);
/* A paint at 1x (map_zoom_begin returned 0): the group's rings and
   the box drawn over the 320x200 PIXELS, under the cursor. */
void map_zoom_overlay(unsigned *pixels);
/* The window title's tail for the group ("" without one), and whether
   it changed since the last call. */
const char *map_zoom_title(void);
int map_zoom_title_changed(void);
/* F2 turning the enhancements off: back to 1x, the paint to repaint. */
void map_zoom_reset(void);
/* Whether the last paint was zoomed. */
int map_zoom_shown(void);

#endif
