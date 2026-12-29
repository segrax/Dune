/* Compare the state at CD 14057 before followers and room reactions. */
#include "actors.h"
#include "archive.h"
#include "init.h"
#include "state.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init()) return 1;
    const World initial=world;
    const Session base=session;
    const uint8_t stages[]={0,35,36,83,84,160};
    for (unsigned id=1;id<=70;++id) {
        for (unsigned pass=0;pass<24;++pass) {
            world=initial;
            session=base;
            world.stage=stages[pass%6];
            world.allied_losses=world.hostile_losses=55;
            session.journey_count=77;
            Site *site=&world.sites[id-1];
            /* The one discovery which advances the plot has a separate
               story comparison. Here we exercise ordinary revelations. */
            if (site->region==3 && site->name==6) site->flags&=127;
            if (pass>=18) site->flags|=2;
            for (unsigned i=0;i<9;++i) {
                Actor *actor=&world.actors[i];
                if (pass<6) continue;
                actor->site=1;
                actor->mode=128;
                actor->type=32;
                actor->room=pass<12 ? 1 : 7;
                actor->flags=4;
                if (pass>=18) {
                    if (i%3==0) {
                        actor->flags|=64;
                    } else if (i%3==1) {
                        actor->site=13;
                        actor->type=world.sites[12].type;
                        actor->room=1;
                    } else {
                        actor->room=(uint8_t)site->longitude;
                        actor->type=(uint8_t)(site->longitude>>8);
                        actor->mode=(uint8_t)site->latitude;
                        actor->site=site->latitude<0 ? 255 : 0;
                    }
                }
            }
            putchar(id);
            fwrite(&world,1,sizeof world,stdout);
            fwrite(&session,1,sizeof session,stdout);
            actors_enter_site(id);
            fwrite(&world,1,sizeof world,stdout);
            fwrite(&session,1,sizeof session,stdout);
            uint16_t next=random_range(65535);
            fwrite(&next,1,sizeof next,stdout);
        }
    }
    game_shutdown();
    archive_close();
    return ferror(stdout);
}
