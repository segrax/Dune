#ifndef DUNE_MAP_WIDE_H
#define DUNE_MAP_WIDE_H

#include <stdint.h>

/* Port: enhancement, enhance.h. The detail map's projection (1B647
   world_to_map_screen, 1B6C3 map_terrain) carried past its 312x144
   viewport over the whole planet, for the window's zoomed map. The
   coordinates are the detail map's picture pixels: the centre LONGITUDE,
   LATITUDE0 at 160,76, four pixels per latitude row and eight per
   sample of the row's ring; the dispatch inset's hooks below keep its
   page pixels. Nothing here writes game state. */

/* The terrain of every ring, colour indices (16..31; 0 off the planet),
   WIDTH by HEIGHT from picture pixel LEFT,TOP. Rebuilt when the centre
   longitude changes. NULL without the map. */
const uint8_t *map_wide_terrain(uint16_t longitude,int latitude0,
                                int *left,int *top,int *width,int *height);
/* map.c's side, read only. The detail centre 197C/197E the page's map
   was drawn at, and 15AB3's backdrop of it: terrain, vegetation, sites,
   the player and the HUD's centrepiece at 150,137, without the troops
   or the panels. */
void map_wide_centre(uint16_t *lon,int *lat);
const uint8_t *map_wide_backdrop(void);

/* A sprite of the detail map: ONMAP or (ICONES) ICONES SPRITE with its
   centre (1C202, 15DCE), its top left corner (a moving sprite entry) or
   its bottom left corner (16322) at X,Y. The vegetation, the sites and
   the player are part of map_wide_backdrop within the viewport, the
   troops never. */
enum { MAP_WIDE_CENTRED, MAP_WIDE_CORNER, MAP_WIDE_BOTTOM };
enum { MAP_WIDE_VEGETATION, MAP_WIDE_SITE, MAP_WIDE_PLAYER, MAP_WIDE_TROOP };
/* TROOP: a troop's marker (not the focus ring), the troop's number
   (MAP_WIDE_TROOP only, else 0); LISTED: an entry of the moving sprite
   list, which the 1x page shows. */
typedef struct { uint8_t icones, anchor, kind; uint16_t sprite; int x, y; uint8_t troop, listed; } MapWideMark;
typedef void MapWideVisit(void *context,const MapWideMark *mark);
/* Every sprite the detail map would draw if it were the whole planet,
   in its drawing order: vegetation, sites, the player, the troops. The
   troops beyond the moving sprite list step their sequences with it. */
void map_wide_marks(MapWideVisit *visit,void *context);
/* The site (1..70) nearest picture pixel X,Y of the strategy map
   among the visible sietches and palaces (find_nearest_map_sietch's
   type below 31h, its distance |dx|+|dy|), the whole planet about
   the detail centre; 0 for none closer than LIMIT. */
int map_wide_site_at(int x,int y,int limit);
/* The count of 16B34's steps of the whole list: it changes when the
   markers do. */
unsigned map_wide_marker_clock(void);

/* A panel over the map, LEFT..RIGHT by TOP..BOTTOM on the page; the
   popup opened from the page's point X,Y. A troop's report 18E9 (DBE0)
   and its stored equipment 1940 (DBE2) are panels too. */
enum { MAP_WIDE_INSET, MAP_WIDE_POPUP, MAP_WIDE_INSTRUCTIONS, MAP_WIDE_REPORT, MAP_WIDE_STORED };
enum { MAP_WIDE_PANELS=5 };
typedef struct { int left, top, right, bottom, kind, x, y; } MapWidePanel;
/* The panels up now, in drawing order; *DIRECT while the pointer must
   keep page coordinates (an inset being dragged). */
int map_wide_panels(MapWidePanel panels[MAP_WIDE_PANELS],int *direct);
/* The transition the window shows now (map_popup_frame on the strategy
   map, a report's opening, the dispatch inset's zoom), NULL without one:
   its outlines are the pixels where it differs from *BACK. *POPUP is
   the popup it opens (kind MAP_WIDE_POPUP), else of kind -1. */
const uint8_t *map_wide_effect(const uint8_t **back,MapWidePanel *popup);

/* The dispatch inset 4710 (a troop's or the prospector's destination,
   1542F through redraw_region_overview): its corner *LEFT,*TOP, and 1
   while it is up and still (not zooming open). Its body is the 160x89
   from the corner plus 5,7 about the centre at the corner plus 85,51,
   two page pixels a sample and one a latitude row (1B647's overview
   scale, a quarter of the detail map's). */
int map_wide_inset(int *left,int *top);
/* Its centre 1980/1982 (draw_overview_body keeps the latitude within
   +-42). */
void map_wide_inset_centre(uint16_t *lon,int *lat);
/* Its regions (1B714's rows, 395D's colours and borders) on every ring
   about the centre LONGITUDE, LATITUDE0: colour indices WIDTH by HEIGHT
   from *LEFT,*TOP page pixels off the body's centre, 0 off the planet.
   NULL without MAP2. */
const uint8_t *map_wide_regions(uint16_t longitude,int latitude0,
                                int *left,int *top,int *width,int *height);
/* Its marks were the body the whole planet, in page pixels: the sites
   (ICONES, centred), the detail viewport's dashed outline, the troop's
   ICONES 54 (bottom left) and its dashed route, in 1542F's order. */
typedef struct { int x0, y0, x1, y1; uint8_t colour; } MapWideLine;
typedef void MapWideLineVisit(void *context,const MapWideLine *line);
void map_wide_inset_marks(MapWideVisit *visit,MapWideLineVisit *line,void *context);
/* The site a click at page point X,Y of the body picks (map_pick), 0
   for none, and its marker's place *SX,*SY. */
int map_wide_inset_pick(int x,int y,int *sx,int *sy);

/* The position under picture pixel X,Y; 0 off the planet. */
int map_wide_locate(int x,int y,uint16_t longitude,int latitude0,
                    uint16_t *lon,int *lat);
/* 1B647 for any row of the table. */
void map_wide_project(uint16_t lon,int lat,uint16_t longitude,int latitude0,int *x,int *y);
/* The centre *LONGITUDE, *LATITUDE0 (within 15A9A's +-75) that puts
   LON, LAT at picture pixel X,Y. */
void map_wide_aim(uint16_t lon,int lat,int x,int y,uint16_t *longitude,int *latitude0);

#endif
