/* Emit world images before and after set_start_location for CD 108F0. */
#include "intro.h"
#include "state.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8);
}

int main(void)
{
    /* DX and BX pairs passed by the montage, prologue and credits. */
    static const uint16_t calls[][2]={
        {0x200a,0x0180}, {0x2003,0x0180}, {0x2006,0x0180}, {0x2004,0x0180},
        {0x2008,0x0180}, {0x3002,0x0280}, {0x0703,0x1180}, {0x0802,0x1080},
        {0x1005,0x3f80}, {0x0803,0x1080}
    };
    uint32_t seed=0x1c551;
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    put_word(sizeof world);
    for (int n=0; n<256; ++n) {
        uint8_t *bytes=(uint8_t *)&world;
        unsigned dx,bx;
        for (size_t i=0; i<sizeof world; ++i) {
            seed=seed*1103515245u+12345u;
            bytes[i]=(uint8_t)(seed>>16);
        }
        if (n<(int)(sizeof calls/sizeof *calls)) {
            dx=calls[n][0];
            bx=calls[n][1];
        } else {
            seed=seed*1103515245u+12345u;
            dx=seed>>16;
            seed=seed*1103515245u+12345u;
            bx=seed>>16;
        }
        put_word(dx);
        put_word(bx);
        fwrite(&world,1,sizeof world,stdout);
        set_start_location(dx,bx);
        fwrite(&world,1,sizeof world,stdout);
    }
    return ferror(stdout);
}
