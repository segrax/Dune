#include "archive.h"
#include "init.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include "variant.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"variant line %d failed %s\n",__LINE__,#x); return 0; } } while (0)

static int trace;

static unsigned word(const uint8_t *p)
{
    return p[0] | p[1]<<8;
}

static void write_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8);
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *data=archive_load(name,&size);
    CHECK(data && size<=65535);
    write_word((unsigned)size);
    fwrite(data,1,size,stdout);
    free(data);
    return 1;
}

static void selectors(void)
{
    static const unsigned flags[]={0,1,16,17,0x57};
    static const unsigned values[]={0,1,2,4,5,6,8,9,10,255,256,257,65535};
    for (unsigned i=0;i<sizeof flags/sizeof *flags;++i) {
        for (unsigned code=0x80;code<=0x8f;++code)
            for (unsigned id=0;id<=333;++id)
                write_word(voice_command_variant(flags[i],code,id));
        for (unsigned at=0;at<256;++at)
            for (unsigned j=0;j<sizeof values/sizeof *values;++j)
                write_word(voice_number_variant(flags[i],at,values[j]));
    }
}

static int spoken(unsigned bank,unsigned id,unsigned section,unsigned flags)
{
    char plain[1024],speech[1024];
    unsigned seed=random_masked_state(), suffix=VOICE_UNSELECTED;
    int status=text_read(bank,id,section,plain,sizeof plain);
    CHECK(status && random_masked_state()==seed);
    CHECK(text_spoken(bank,id,section,speech,sizeof speech,flags,&suffix)==status);
    CHECK(!strcmp(plain,speech) && suffix<26);
    if (!(flags&16)) CHECK(suffix==section && random_masked_state()==seed);
    if (bank==2 && id==165 && (flags&16)) {
        CHECK(suffix==world.days_late && random_masked_state()==seed);
        char path[24];
        sprintf(path,"PL\\PL00AI%s.VOC",(char[2]){suffix ? (char)('A'+suffix) : 0,0});
        size_t size;
        uint8_t *voice=archive_load(path,&size);
        CHECK(voice && size>32 && !memcmp(voice,"Creative Voice File",19));
        free(voice);
    }
    if (trace) {
        putchar(bank);
        write_word(id);
        putchar(section);
        putchar(flags);
        putchar(suffix);
        write_word(random_masked_state());
        write_word((unsigned)strlen(speech));
        fputs(speech,stdout);
    }
    return 1;
}

/* Use all the flagged rows, even when the same phrase occurs twice.
   Vary both saturating numbers and the embedded command selections. */
static int phrases(unsigned value)
{
    world.days_late=(uint8_t)value;
    world.current_production=(uint16_t)value;
    world.stationed_enemies=(uint8_t)value;
    world.equipment_counts[0]=(uint8_t)value;
    world.place_name_id=1;
    world.place_suffix_id=13;
    world.player_name_id=(uint16_t)(264+value%3);
    world.equipment_name_id=world.item_text_id=(uint16_t)(232+value%7);
    world.direction_text_id=(uint16_t)(218+value%8);
    world.job_text_id=(uint16_t)(24+value);
    world.occupation_age_text_id=(uint16_t)(115+value%2);
    for (unsigned i=0;i<3;++i) world.skill_text_ids[i]=(uint16_t)(209+(i+value)%7);
    if (trace) {
        write_word(sizeof world);
        fwrite(&world,1,sizeof world,stdout);
        /* The figures DOS callers write into the command bank. */
        write_word(world.occupation_age_text_id==115 ? world.assignment_ticks>>4 : 65535);
        write_word(game_day());
        write_word(world.charisma/2);
        write_word(world.troops_recruited);
    }
    unsigned count=0;
    for (size_t g=0;g<dialogue.count;++g) {
        const uint8_t *p=dialogue.entries[g];
        const uint8_t *end=g+1<dialogue.count ? dialogue.entries[g+1] : dialogue.bytes+dialogue.size;
        for (;end-p>=4 && word(p)!=65535;p+=4) {
            if (!(p[0]&16)) continue;
            unsigned id=(p[2]&3)*256+p[3];
            CHECK(spoken(g<48 ? 1 : 2,id,0,p[0]));
            ++count;
        }
    }
    CHECK(count==61);
    /* The ordinary multi-page line also exercises section OR variant. */
    CHECK(spoken(1,23,1,0));
    CHECK(spoken(1,23,1,16));
    CHECK(spoken(1,23,2,16));
    return 1;
}

static int check(void)
{
    CHECK(archive_open("data/DUNE.DAT") && game_init(42));
    CHECK(state_init());
    /* Actor 11's first line sets the base for the PL00A archive check. */
    CHECK(dialogue.count>=96);
    unsigned group=11*8;
    while (group<12*8 && word(dialogue.entries[group])==65535) ++group;
    CHECK(group<12*8);
    const uint8_t *first=dialogue.entries[group];
    CHECK((first[2]&3)*256+first[3]==156);
    CHECK(voice_command_variant(16,0x83,238)==6);
    CHECK(voice_command_variant(17,0x88,215)==6);
    CHECK(voice_command_variant(16,0x88,215)==VOICE_UNSELECTED);
    CHECK(voice_number_variant(16,0x55,0)==4);
    CHECK(voice_number_variant(17,0x44,257)==0);
    CHECK(voice_number_variant(1,0x44,257)==VOICE_UNSELECTED);
    if (trace) selectors();
    for (unsigned lang=0;lang<7;++lang) {
        CHECK(text_language(lang));
        if (trace) {
            char name[24];
            sprintf(name,"COMMAND%u.HSQ",lang+1);
            CHECK(resource(name));
            for (int bank=1;bank<=2;++bank) {
                sprintf(name,"PHRASE%u%d.HSQ",lang+1,bank);
                CHECK(resource(name));
            }
        }
        for (unsigned i=0;i<9;++i) CHECK(phrases(i));
    }
    return !ferror(stdout);
}

int main(int argc,char **argv)
{
    trace=argc==2 && !strcmp(argv[1],"--dos");
#ifdef _WIN32
    if (trace && _setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    int ok=check();
    text_close();
    game_shutdown();
    archive_close();
    return !ok;
}
