/* Emit native course changes for tools/check_flight_course.py: play.c's
   play_back_to_start (150A5) and play_towards_nearest (150C4) over
   seeded flight states. For each scenario it writes the command byte,
   the World image (DS:0000..1260) and DC00, then the tags of the calls
   the check stubs on the DOS side (R for 1CA1B, I for 12EB2) and the
   World image after. The probe includes play.c so that those calls,
   and the port's flight_draw, reach its recorders. */
#define flight_restart_film probe_restart_film
#define install_flight_commands probe_install
#define flight_draw probe_draw
#include "../src/play.c"
#undef flight_restart_film
#undef install_flight_commands
#undef flight_draw
#include "../src/dos_image.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static char calls[8];
static int called;

void probe_restart_film(unsigned elapsed_ms) { (void)elapsed_ms; calls[called++]='R'; }
void probe_install(void) { calls[called++]='I'; }
int probe_draw(uint8_t *screen,unsigned *pal,unsigned elapsed_ms)
{
    (void)screen; (void)pal; (void)elapsed_ms;
    return 1;
}

static uint32_t seed=12345;
static unsigned next(unsigned range)
{
    seed=seed*1103515245u+12345u;
    return (seed>>16)%range;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    enum { SCENARIOS=200 };
    putchar(SCENARIOS);
    for (int n=0;n<SCENARIOS;++n) {
        int back=n&1;
        world=world_image;
        int sites=0;
        while (sites<70 && !(world.sites[sites].region==255 && world.sites[sites].name==255)) ++sites;
        for (int i=0;i<sites;++i)
            if (next(3)==0) world.sites[i].flags^=128;
        world.flight=(uint8_t)(1+next(2));
        world.longitude=(uint16_t)next(65536);
        world.mode=(uint8_t)(next(180)-90);
        if (n%10==4) {
            /* 1407E reads the location's site when [6] is 80h. */
            world.mode=128;
            world.location=(uint16_t)site_offset(&world.sites[next(sites)]);
        }
        world.last_site=(uint16_t)site_offset(&world.sites[next(sites)]);
        world.travel_destination=(uint16_t)site_offset(&world.sites[next(sites)]);
        world.bearing=(uint8_t)next(256);
        world.manual_heading=(uint8_t)next(2);
        world.flight_panel_lock=(uint8_t)next(2);
        world.exploration=(uint8_t)(next(2) ? 255 : next(4));
        world.latitude_fraction=(uint16_t)next(256);
        uint16_t film=(uint16_t)(2+next(4));
        runtime.films.current=film;
        putchar(back);
        fwrite(&world,sizeof world,1,stdout);
        fwrite(&film,2,1,stdout);
        called=0;
        int result=back ? play_back_to_start() : play_towards_nearest();
        if (result!=1) return 2;
        putchar(called);
        fwrite(calls,1,(size_t)called,stdout);
        fwrite(&world,sizeof world,1,stdout);
    }
    return 0;
}
