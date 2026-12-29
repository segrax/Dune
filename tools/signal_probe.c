/* Emit native frames for tools/check_signal.py: transition.c's
   draw_report_signal, the 12CC7 callback that 12C9A installs, over the
   VIS page that message_background's 1C2F2 draws. The trace is the VIS
   page (the back page 12C9A leaves), the starting front page (a pattern
   of row and column) and then rows 0..151 of the front page after each
   of 320 calls from the driver's load state, which pass the 3521 wrap
   twice. */
#include "archive.h"
#include "sprite.h"
#include "transition.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main(void)
{
    static uint8_t back[64000], screen[64000];
    static unsigned colors[256];
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT")) return 1;
    size_t length;
    uint8_t *art=archive_load("VIS.HSQ",&length);
    if (!art || !sprite_draw(art,length,0,back,colors,0,0)) return 2;
    free(art);
    for (unsigned i=0;i<sizeof screen;++i) screen[i]=(uint8_t)(i/320*7+i%320);
    fwrite(back,1,sizeof back,stdout);
    fwrite(screen,1,sizeof screen,stdout);
    for (unsigned phase=0;phase<320;++phase) {
        draw_report_signal(screen,back);
        fwrite(screen,1,320*152,stdout);
    }
    archive_close();
    return ferror(stdout);
}
