#include "archive.h"
#include "effects.h"
#include "hud.h"
#include "init.h"
#include "location.h"
#include "room.h"
#include "sprite.h"
#include "stars.h"
#include "state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"shipment:%d %s\n",__LINE__,#expr); return 1; } } while (0)

typedef struct {
    uint8_t page[64000];
    unsigned colors[256];
} Image;
static Image start, resume, current, final;
static unsigned cues[16], count;

static void record(unsigned cue)
{
    if (count<16) cues[count++]=cue;
}

static int resource(const char *name)
{
    size_t n;
    uint8_t *data=archive_load(name,&n);
    uint16_t size=(uint16_t)n;
    int ok=data && n==size && fwrite(&size,2,1,stdout)==1 && fwrite(data,1,n,stdout)==n;
    free(data);
    return ok;
}

static int emit(const Image *image)
{
    uint8_t dac[768];
    for (int i=0;i<256;++i) {
        dac[3*i]=(uint8_t)(image->colors[i]>>18);
        dac[3*i+1]=(image->colors[i]>>10)&63;
        dac[3*i+2]=(image->colors[i]>>2)&63;
    }
    return fwrite(image->page,sizeof image->page,1,stdout)==1 &&
           fwrite(dac,sizeof dac,1,stdout)==1;
}

static int setup(void)
{
    if (!game_init(42) || !state_init()) return 0;
    world.panel_frame=4;
    count=0;
    if (!shipment_begin(start.page,start.colors)) return 0;
    shipment_return_room(resume.page,resume.colors);
    return 1;
}

static int advance(unsigned ticks,int input,int speaking)
{
    return shipment_advance(ticks,input,speaking,current.page,current.colors,record);
}

int main(int argc,char **argv)
{
    static const unsigned expected[]={EFFECT_CONNECT,SHIP_VOICE,EFFECT_SHIPMENT,
                                      SHIP_RELEASE,EFFECT_CONNECT,EFFECT_DISCONNECT};
    int trace=argc==2 && !strcmp(argv[1],"--dos");
    CHECK(archive_open("data/DUNE.DAT") && game_init(42) && state_init());
    CHECK(vga_initial_palette(start.colors));
    for (int i=320*152;i<64000;++i) start.page[i]=(uint8_t)(i*13+i/320);
    world.palace_rooms[7].variant=39;
    CHECK(location_draw(start.page,start.colors,1,8,ROOM_BACKDROP));
    CHECK(hud_panel_animation(start.page,4));
    resume=start;
    world.palace_rooms[7].variant=40;
    CHECK(location_draw(resume.page,resume.colors,1,8,ROOM_BACKDROP));
    CHECK(hud_panel_animation(resume.page,4));
    if (trace) {
#ifdef _WIN32
        CHECK(_setmode(_fileno(stdout),_O_BINARY)!=-1);
#endif
        CHECK(resource("DNVGA.HSQ") && resource("COMM.HSQ") &&
              resource("STARS.HSQ") && resource("ICONES.HSQ"));
        CHECK(emit(&start) && emit(&resume));
    }
    CHECK(setup());
    /* Sample every CD draw, wait and transition step, including the idle frame. */
    static const unsigned spans[][2]={
        {33,9},{218,1},{1,100},{216,1},{24,12},{1,200},
        {55,12},{216,1},{218,1},{5,9},{1,0}
    };
    unsigned ticks=0;
    for (unsigned i=0;i<sizeof spans/sizeof *spans;++i)
        for (unsigned j=0;j<spans[i][0];++j) {
            CHECK(advance(ticks,0,0)==(spans[i][1]!=0));
            ticks=spans[i][1];
            if (trace) {
                uint16_t meta[]={(uint16_t)count,random_masked_state()};
                CHECK(fwrite(meta,sizeof meta,1,stdout)==1 && emit(&current));
            }
        }
    CHECK(count==6 && !memcmp(expected,cues,sizeof expected));
    final=current;
    uint16_t seed=random_masked_state();
    CHECK(setup());
    CHECK(advance(5000,0,0)==0 && !memcmp(&current,&final,sizeof final));
    CHECK(count==6 && !memcmp(expected,cues,sizeof expected) && seed==random_masked_state());
    CHECK(setup());
    CHECK(advance(515,0,0)==1 && count==1);
    CHECK(advance(0,1,0)==1 && advance(216+288,0,0)==1 && count==2);
    CHECK(advance(5000,1,1)==1 && count==2);
    CHECK(advance(5000,0,0)==0 && !memcmp(&current,&final,sizeof final));
    CHECK(count==6 && !memcmp(expected,cues,sizeof expected) && seed==random_masked_state());
    game_shutdown();
    archive_close();
    return 0;
}
