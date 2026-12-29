/* The map.c statics used by tools/page_probe.c. */
#include "../src/map.c"

void page_restore_front_intersection(uint8_t *back,const uint8_t *front,
                                     const PanelBounds *panel,const PanelBounds *clip);
void page_fill_report_phrase(uint8_t *page,int y,int height);

/* 1C7D4 */
void page_restore_front_intersection(uint8_t *back,const uint8_t *front,
                                     const PanelBounds *panel,const PanelBounds *clip)
{
    restore_front_intersection(back,front,panel,clip);
}

/* 18FD1 */
void page_fill_report_phrase(uint8_t *page,int y,int height)
{
    fill_report_phrase(page,y,height);
}
