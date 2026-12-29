/* Emit each SAL polygon separately so later drawing cannot hide errors. */
#include "archive.h"
#include "room.h"
#include "play.h"
#include "actors.h"
#include "location.h"
#include "state.h"
#include "init.h"
#include "travel.h"
#include "harvester.h"
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

static unsigned word(const uint8_t *p)
{
    return p[0]+256u*p[1];
}

static void block(const uint8_t *p,size_t size)
{
    putchar(size&255);
    putchar((int)(size>>8));
    fwrite(p,1,size,stdout);
}

static int trace(const uint8_t *data,size_t size)
{
    static uint8_t page[64000];
    for (unsigned i=0;i<word(data);i+=2) {
        unsigned start=word(data+i);
        size_t limit=i+2<word(data) ? word(data+i+2) : size;
        if (start>=limit || limit>size) continue;
        const uint8_t *p=data+start+1,*end=data+limit;
        while (end-p>=2) {
            unsigned cmd=word(p);
            if (cmd==65535) break;
            if ((cmd&0xff00)==0xc000) {
                if (end-p<10) return 0;
                p+=10;
            } else if (cmd&0x8000) {
                memset(page,0xa5,sizeof page);
                const uint8_t *next=room_polygon(page,cmd,p+2,end);
                if (!next) return 0;
                block(p,next-p);
                fwrite(page,1,320*152,stdout);
                p=next;
            } else {
                if (end-p<5) return 0;
                p+=5;
            }
        }
    }
    return !ferror(stdout);
}

static int commands(void)
{
    if (!game_init(42) || !state_init()) return 1;
    const World initial=world;
    for (int kind=0;kind<8;++kind) {
        for (int pass=0;pass<64;++pass) {
            unsigned ids[5]={0};
            world=initial;
            world.ticks=(uint16_t)pass;
            world.stage=(pass&1) ? 79 : 78;
            world.flight=0;
            world.site=kind==7 ? 2 : 1;
            world.mode=kind==0 ? 0 : 128;
            world.room=kind<4 ? 1 : kind==4 ? 9 : kind==5 ? 3 : 8;
            world.battle=kind==1;
            world.sites[0].equipment[1]=(uint8_t)(kind==2);
            world.transmission_count=(uint8_t)(pass%4);
            world.unread_transmissions=(uint8_t)((pass/4)%(world.transmission_count+1));
            fwrite(&world,1,sizeof world,stdout);
            session.interruption=(uint8_t)((pass>>4)&1);
            putchar(session.interruption);
            unsigned count=play_location_commands(ids);
            putchar(world.palace_rooms[7].variant);
            putchar(count);
            for (unsigned j=0;j<count;++j) {
                putchar(ids[j]&255);
                putchar(ids[j]>>8);
            }
        }
    }
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

static int exterior(void)
{
    if (!game_init(42) || !state_init()) return 1;
    if (world_map_size>65535) return 1;
    block(world_map,world_map_size);
    fwrite(latitude,1,sizeof latitude,stdout);
    for (int i=0;i<146;++i) {
        if (i!=41 && i!=49 && !(i>=60 && i<=84 && i!=65) && !(i>=114 && i<=145)) continue;
        size_t size;
        uint8_t *data=archive_load(resource_name(i),&size);
        if (!data || size>65535) { fprintf(stderr,"Invalid sheet %d\n",i); return 1; }
        putchar(i);
        block(data,size);
        free(data);
    }
    putchar(255);
    ui.opening=0;
    const World initial=world;
    for (int n=0;n<70;++n) {
        for (int pass=0;pass<8;++pass) {
            static uint8_t page[64000];
            unsigned palette[256]={0};
            memset(page,0,sizeof page);
            world=initial;
            memset(&session,0,sizeof session);
            Site *site=&world.sites[n];
            site->equipment[0]=2;
            world.last_site=(uint16_t)site_offset(site);
            world.ticks=(uint16_t)(n+pass*49);
            world.longitude=(uint16_t)(site->longitude+(pass>=6 ? 9+n : 0));
            world.mode=(uint8_t)site->latitude;
            world.site=(uint8_t)pass;
            world.flight=0;
            world.current_type=255;
            world.location=0;
            if (pass==7) site->flags|=1;
            fwrite(&world,1,sizeof world,stdout);
            fwrite(&session,1,sizeof session,stdout);
            if (!travel_background(page,palette)) {
                fprintf(stderr,"Cannot draw exterior %d pass %d\n",n+1,pass);
                return 1;
            }
            fwrite(page,1,320*152,stdout);
            putchar(world.harvester_visible);
            putchar(session.working_harvesters);
            putchar(session.total_harvesters);
            for (int i=0;i<256;++i)
                for (int shift=18;shift>=2;shift-=8)
                    putchar((palette[i]>>shift)&63);
        }
    }
    harvester_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

static int rooms(const char *const *names)
{
    if (!game_init(42) || !state_init()) return 1;
    for (unsigned i=0;i<5;++i) {
        size_t size;
        uint8_t *data=archive_load(names[i],&size);
        if (!data || size>65535) { fprintf(stderr,"Missing %u\n",i); return 1; }
        block(data,size);
        free(data);
    }
    for (unsigned i=0;i<210;++i) {
        if (!(i>=20 && i<=32 && i!=28) && i!=38 && i!=40 && i!=41 && i!=51 && i!=60 && i!=114 && i!=118 &&
            !(i>=122 && i<=127) && i!=132) continue;
        size_t size;
        uint8_t *data=archive_load(resource_name(i),&size);
        if (!data || size>65535) return 1;
        putchar(i);
        block(data,size);
        free(data);
    }
    putchar(255);
    ui.opening=0;
    const World initial=world;
    for (int site=1;site<=70;++site) {
        int count=location_rooms(site);
        for (int room=1;room<=count;++room) {
            for (int pass=0;pass<4;++pass) {
                static uint8_t page[64000];
                unsigned palette[256]={0};
                memset(page,0,sizeof page);
                world=initial;
                memset(&session,0,sizeof session);
                const Site *place=&world.sites[site-1];
                world.ticks=(uint16_t)(site+room+pass*50);
                if (pass==2) {
                    world.sites[site-1].equipment[1]=2;
                    world.actor_slot_rotation=9;
                    world.stage=24;
                }
                actors_relocate(room+256*place->type,128+256*site);
                if (pass==1) session.room_flags=128;
                if (pass==3) {
                    /* Exercise the numbered chief slots independently
                       of the opening placement of the 67 troops. */
                    world.present=0x8000;
                    world.followers=0;
                    session.chief_count=3;
                    for (int n=0;n<3;++n)
                        session.chiefs[n]=(uint16_t)troop_offset(&world.troops[(site+n)%67]);
                }
                fwrite(&world,1,sizeof world,stdout);
                fwrite(&session,1,sizeof session,stdout);
                putchar(travel_available());
                if (!location_draw(page,palette,site,room,pass==1 ? -1 : -2)) {
                    fprintf(stderr,"Cannot draw %d/%d pass %d\n",site,room,pass);
                    return 1;
                }
                fwrite(page,1,320*152,stdout);
                fwrite(session.anchors,1,sizeof session.anchors,stdout);
                putchar(session.chief_slot);
                for (int i=0;i<256;++i)
                    for (int shift=18;shift>=2;shift-=8)
                        putchar((palette[i]>>shift)&63);
            }
        }
    }
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

int main(int argc,char **argv)
{
    const char *names[]={"DNVGA.HSQ","PALACE.SAL","SIET.SAL","HARK.SAL","VILG.SAL"};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT")) return 1;
    if (argc==2 && !strcmp(argv[1],"--commands")) return commands();
    if (argc==2 && !strcmp(argv[1],"--exterior")) {
        size_t size;
        uint8_t *driver=archive_load(names[0],&size);
        if (!driver || size>65535) return 1;
        block(driver,size);
        free(driver);
        return exterior();
    }
    if (argc==2 && !strcmp(argv[1],"--rooms")) return rooms(names);
    for (unsigned i=0;i<5;++i) {
        size_t size;
        uint8_t *data=archive_load(names[i],&size);
        if (!data || size<2 || size>65535) return 1;
        if (!i) block(data,size);
        else {
            if (!trace(data,size)) return 1;
            block(data,0);
        }
        free(data);
    }
    archive_close();
    return ferror(stdout);
}
