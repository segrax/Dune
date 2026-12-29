#include "archive.h"
#include "text.h"
#include "state.h"
#include "portrait.h"
#include "hud.h"
#include "init.h"
#include "timegame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#define CHECK(x) do { if (!(x)) {printf("Failed at %d: %s\n",__LINE__,#x);return 1;} } while (0)
static uint8_t page[64000], snapshot[64000];
static unsigned palette[256];

/* 199BE steps the body, then 1D9D2 runs 1A7C2 on the CE7A ticks the
   same time adds. A smaller time starts a new face's clock. */
static int voice_step(unsigned ms,uint8_t *pg,unsigned *pal)
{
    static unsigned last;
    if (ms<last) last=0;
    int result=portrait_step(ms,pg,pal);
    if (result<0) return result;
    time_callbacks_tick(ms/5-last/5);
    last=ms;
    return result>0 || portrait_voice_drawn();
}

static int merchant_mouths(void)
{
    /* Run 1978E then 19DE3 in DNCDPRG with DNVGA, one first cue
       from each of PN008O, PN001O, PN004O, PN002O and PN013O. */
    static const unsigned voice[]={8,1,4,2,0x13};
    static const uint32_t second[]={0xd18d6845,0xd109771e,0xb506fe15,
                                    0x9f5e3b05,0x949bf534,0x442f0394};
    static const uint32_t expected[6][5]={
        {0x81e6c2bb,0x6f1f1628,0x719e3ba5,0xbb634922,0xd2b5bd69},
        {0xd00f7bd6,0x51de2689,0xf21f24af,0x66e08572,0xcb0c5f7b},
        {0xa59d030f,0x3fadc4a5,0x54a1249c,0x6b65bc6d,0xb23be942},
        {0x76560751,0x41fc7646,0x6a403aca,0x9dff75ad,0x25e793bc},
        {0xc712c9e3,0x89bc3d40,0x949bf534,0x3f8b576b,0x49527f66},
        {0x140efd92,0xad9c59a9,0x2ef616b4,0x4164b39b,0xfcd0368c}
    };
    uint16_t location=world.location;
    uint8_t region=world.sites[0].region;
    world.location=(uint16_t)site_offset(world.sites);
    for (unsigned i=0;i<6;++i) {
        world.sites[0].region=(uint8_t)(2*i+1);
        for (unsigned cue=0;cue<5;++cue) {
            memset(page,0,sizeof page);
            CHECK(portrait_open(13,-1,voice[cue],0,page,palette));
            uint32_t hash=2166136261u;
            for (int k=0;k<320*152;++k) hash=(hash^page[k])*16777619u;
            if (hash!=expected[i][cue])
                printf("Merchant %u cue %u got %08x\n",i,cue,hash);
            CHECK(hash==expected[i][cue]);
        }
        /* PN005O starts with shapes 1 and 2 exactly eight ticks apart. */
        memset(page,0,sizeof page);
        CHECK(portrait_open(13,-1,5,0,page,palette));
        CHECK(!voice_step(39,page,palette));
        CHECK(voice_step(40,page,palette)==1);
        uint32_t hash=2166136261u;
        for (int k=0;k<320*152;++k) hash=(hash^page[k])*16777619u;
        CHECK(hash==second[i]);
    }
    /* 1A7C2 runs once per 1D9D2 pass. A pass that crosses the last
       cue reaches the FFh before the borrow and goes to 1A789 without
       drawing that cue, so only the mouth can differ from stepping the
       callbacks in order. The body and the end of the line agree. */
    world.sites[0].region=1;
    for (unsigned pass=0;pass<2;++pass) {
        CHECK(game_init(42));
        memset(page,0,sizeof page);
        CHECK(portrait_open(13,-1,0x13,0,page,palette));
        for (unsigned ms=0;ms<=4800;ms+=pass ? 4800 : 40)
            CHECK(voice_step(ms,page,palette)>=0);
        CHECK(!test_voice_active());
        if (!pass) memcpy(snapshot,page,sizeof snapshot);
        else {
            const PanelBounds *box=&mouth_bounds[13];
            for (int k=0;k<320*152;++k)
                if (k%320<box->left || k%320>=box->right || k/320<box->top || k/320>=box->bottom)
                    CHECK(snapshot[k]==page[k]);
        }
    }
    world.location=location;
    world.sites[0].region=region;
    /* Every chief reports from the PO bank. For these two lines 1A722
       makes 47C4h 0Ch but keeps the PO file. The face is the one 17A6A
       chose: HARK for a captive at a contested site, else the troop's. */
    for (unsigned id=0x2c;id<=0x2d;++id) {
        for (unsigned captive=0;captive<2;++captive) {
            CHECK(game_init(42));
            Troop *chief=&world.troops[3];
            chief->task=captive ? 0x25 : 2;
            chief->location=(uint16_t)site_offset(world.sites);
            world.sites[0].flags=2;
            world.sites[0].type=39;
            session.speaker=15;
            session.chiefs[0]=0;
            session.chief_slot=3;
            memset(page,0,sizeof page);
            CHECK(portrait_report(4,page,palette));
            CHECK(ui.portrait_id==(captive ? 12 : 14+4%3));
            CHECK(session.speaker==(captive ? 12 : 15));
            /* 19719 stores 0Fh, 1A722 redirects it and 19F1C reloads the
               HARK sheet into the inset, whichever face it shows. */
            CHECK(portrait_report_voice(id,0));
            CHECK(session.speaker==12 && ui.portrait_id==12);
            /* 17A9C only for the troop's own face. */
            CHECK(captive ? !session.chiefs[0] && session.chief_slot==3 :
                  session.chiefs[0]==troop_offset(chief) && !session.chief_slot);
            CHECK(test_voice_active() && !memcmp(dialogue_voice_name(),"PO\\PO",5));
            /* 19ED5 now takes phrase FEh or FFh from PM, which has
               only 001 to 00F and FFF, so the repeat is silent. */
            CHECK(!portrait_start_voice(15,id,0,0));
            session.speaker=15;
            CHECK(portrait_start_voice(15,id,0,0) && session.speaker==12);
            portrait_close();
        }
    }
    /* The next report's 19719 selects the chief again. */
    session.speaker=15;
    return 0;
}

/* Run DOS 17A6A, 19F1C and 1A774, then 1A7C2 every eight ticks with
   PO001I. Hash the 59 by 59 inset from DNVGA, including background 228. */
static int report_mouths(void)
{
    static const char cues[]="00113222331103311322311111222113330033312331132222111111100000000";
    static const uint32_t expected[][4]={
        {0x1aa0c31f,0x9560758e,0x1d291796,0xfea31fa1},
        {0x1df3afd4,0x51bb2132,0xf7da9be1,0x7db79ff3},
        {0xb884cc78,0x01796f60,0x4b137ce5,0x56a22270},
        {0xd4f9692c,0xbc4004da,0x9ad663ad,0x71c345b7},
        {0x3ac3c8fb,0x84be7b04,0x3c7ab6bf,0xa15db793},
        /* The captive's HARK inset takes the chief's sheet on 19F1C;
           19E75 draws its lips at that sheet's 1BF0h, outside the crop. */
        {0x74f64064,0x74f64064,0x74f64064,0x74f64064}
    };
    for (unsigned i=0;i<6;++i) {
        CHECK(game_init(42) && state_init());
        unsigned id=i==5 ? 1 : i+1;
        unsigned family=i==5 ? 3 : id%3;
        world.troops[id-1].task=i==5 ? 0x22 : 2;
        world.troops[id-1].location=(uint16_t)site_offset(world.sites);
        world.sites[0].flags=2;
        world.sites[0].type=39;
        /* 17A82 leaves 4758h to the last chief, here the same troop. */
        session.chiefs[0]=(uint16_t)troop_offset(&world.troops[id-1]);
        session.chief_slot=0;
        memset(page,0,sizeof page);
        CHECK(portrait_report(id,page,palette) && portrait_report_voice(1,0));
        for (unsigned t=0;t<sizeof cues-1;++t) {
            CHECK(voice_step(t*40,page,palette)>=0);
            CHECK(random_masked_state()==0xa3e3);
            memset(snapshot,228,sizeof snapshot);
            portrait_crop(snapshot,troop_crop[family].x,
                          troop_crop[family].y,palette,palette);
            uint32_t hash=2166136261u;
            for (int y=0;y<59;++y)
                for (int x=0;x<59;++x) hash=(hash^snapshot[y*320+x])*16777619u;
            if (hash!=expected[i][cues[t]-'0'])
                printf("Report %u at %u ms got %08x\n",i,t*40,hash);
            CHECK(hash==expected[i][cues[t]-'0']);
        }
        portrait_close();
    }
    return 0;
}

static int animated_portraits(void)
{
    CHECK(game_init(42) && state_init());
    CHECK(!merchant_mouths());
    /* A silent Leto still moves. At 16 ticks the first frame repeats.
       The next frames use the selected strip independently of speech. */
    memset(page,0,sizeof page);
    CHECK(portrait_open(0,-1,0,0,page,palette));
    memcpy(snapshot,page,sizeof page);
    CHECK(!voice_step(79,page,palette));
    CHECK(voice_step(80,page,palette)==1 && !memcmp(snapshot,page,sizeof page));
    int moved=0;
    for (unsigned ms=160;ms<=2000;ms+=80) {
        CHECK(voice_step(ms,page,palette)>=0);
        moved|=memcmp(snapshot,page,sizeof page)!=0;
    }
    CHECK(moved);
    /* Carthag-Tuek follows a troop's own speech with no intervening gap. */
    ui.opening=0; /* 227Dh is clear in play: 1A70A rebases the place name */
    CHECK(portrait_troop(1,1,0,page,palette));
    CHECK(test_voice_active() && !memcmp(dialogue_voice_name(),"PO\\PO001",8));
    CHECK(portrait_queue_place(0x2d1));
    /* PO001I has 61,932 samples but its 70 cues end after 61,740 (eight
       ticks each). 1A789 opens the place name on the sentinel, before
       the PCM tail. */
    unsigned ms=0;
    while (ms<4000 && memcmp(dialogue_voice_name(),"PO\\PO2D1",8))
        CHECK(voice_step(ms+=5,page,palette)>=0);
    CHECK(ms==70*40 && test_voice_active());
    /* PH00CO has the opposite mismatch. The last 29 cues follow the
       PCM (215,050 samples), including a visible change at cue 258;
       DC2B stays until the FFh after cue 273. */
    CHECK(portrait_open(7,-1,0x0c,0,page,palette));
    for (ms=0;ms<=272*40;ms+=40) CHECK(voice_step(ms,page,palette)>=0);
    CHECK(test_voice_active());
    for (;ms<=275*40;ms+=40) CHECK(voice_step(ms,page,palette)>=0);
    CHECK(!test_voice_active());
    /* The march prompt follows a chief's report, with 0Fh in 47C4h. */
    /* 1811B runs 19EFD in full, which reloads FRM1 over Chani. */
    portrait_close();
    session.speaker=15;
    for (unsigned id=0x15e;id<=0x15f;++id) {
        CHECK(portrait_march_voice(id));
        CHECK(test_voice_active() && !voice_step(500,page,palette));
    }

    /* 1A25B sets up a gesture and a localized amount panel. */
    const unsigned phrases[]={232,234,235,240,159,160,161,162,163};
    for (unsigned i=0;i<sizeof phrases/sizeof *phrases;++i) {
        int actor=i<4 ? 3 : 11;
        portrait_action(0x800+phrases[i]);
        CHECK(session.action==0xa01);
        memset(page,0,sizeof page);
        CHECK(portrait_open(actor,-1,actor==11 ? 3 : 1,0,page,palette));
        CHECK(voice_step(640,page,palette)>=0 && session.action==0xa01);
        CHECK(voice_step(720,page,palette)==1 && session.action==0xa81);
        CHECK(voice_step(2240,page,palette)==1 && session.action==0xa81);
        CHECK(voice_step(2320,page,palette)==1 && session.action==0xa80);
        const PortraitGesture *row=&gestures[session.action_detail];
        CHECK(row->phrase==0x800+phrases[i] &&
              memchr(page+row->y*320+row->x,row->ink,7*320));
        CHECK(portrait_finish_action(0,page,palette)==1);
        CHECK(portrait_finish_action(1500,page,palette)==0 && !session.action);
    }
    /* Replay during a gesture finishes the current eight-frame group,
       then arms the panel for the restarted line (19ED5). */
    portrait_action(0x800+232);
    CHECK(portrait_open(3,-1,1,0,page,palette));
    CHECK(voice_step(720,page,palette)>0 && session.action==0xa81);
    CHECK(portrait_repeat(3,1,0,0,page) && session.action==0xa01);
    CHECK(voice_step(720,page,palette)>0 && session.action==0xa81);
    CHECK(voice_step(2320,page,palette)>=0 && session.action==0xa80);
    CHECK(!portrait_finish_action(1500,page,palette));
    /* 1A258 also queues Duncan's choices and the merchant's price.
       The same gesture can display different amounts without changing
       any pixels until the digits enter the panel. */
    for (unsigned phrase=241;phrase<=252;++phrase) {
        portrait_action(0x800+phrase);
        CHECK(session.action==0xa01 && portrait_open(3,-1,1,0,page,palette));
        CHECK(voice_step(2320,page,palette)>0 && session.action==0xa80);
        CHECK(!portrait_finish_action(1500,page,palette));
    }
    for (unsigned actor=3;actor<=13;actor+=10) {
        unsigned phrase=actor==3 ? 265 : 198;
        for (unsigned pass=0;pass<2;++pass) {
            world.smuggler_debt=(uint16_t)(pass ? 30510 : 709);
            world.trade_price=(uint8_t)(pass ? 135 : 90);
            memset(page,0,sizeof page);
            portrait_action(0x800+phrase);
            CHECK(portrait_open((int)actor,-1,1,0,page,palette));
            CHECK(voice_step(2240,page,palette)>0);
            CHECK((session.action&255)==129);
            if (!pass) memcpy(snapshot,page,sizeof snapshot);
            else CHECK(memcmp(snapshot+76*320,page+76*320,76*320));
            CHECK(voice_step(2320,page,palette)>=0 && (session.action&255)==128);
            CHECK(!portrait_finish_action(1500,page,palette));
        }
    }
    portrait_close();
    game_shutdown();
    return 0;
}

/* Binary input for tools/check_speech.py. Only send the type 5 cue
   block for each voice. No recorded dialogue is part of the trace. */
static int speech_trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    const char *files[]={"DNVGA.HSQ","SMUG.HSQ","FRM1.HSQ","FRM2.HSQ","FRM3.HSQ",
                         "CHAN.HSQ","FREQ.HSQ","PN\\PN013O.VOC","PO\\PO001I.VOC",
                         "PO\\PO2D1O.VOC","PH\\PH00CO.VOC"};
    for (unsigned i=0;i<sizeof files/sizeof *files;++i) {
        size_t size;
        uint8_t *file=archive_load(files[i],&size);
        if (!file) return 1;
        uint32_t length=(uint32_t)size;
        if (i>=7) {
            if (size<34 || file[26]!=5) { free(file); return 1; }
            length=30+file[27]+(file[28]<<8)+(file[29]<<16);
            if (length>size) { free(file); return 1; }
        }
        fwrite(&length,4,1,stdout);
        fwrite(file,1,length,stdout);
        free(file);
    }
    /* Six merchant regions followed by 15 FRM1 and 17 each FRM2/3. */
    for (unsigned i=0;i<=65;++i) {
        if (i==53) continue; /* troop 48 repeats troop 3 */
        if (!game_init(42) || !state_init()) return 1;
        memset(page,0,sizeof page);
        memset(palette,0,sizeof palette);
        world.location=(uint16_t)site_offset(world.sites);
        world.sites[0].region=(uint8_t)(2*i+1);
        unsigned steps=120;
        if (i==56) {
            ui.opening=0; /* 1A70A rebases the place name in play */
            if (!portrait_troop(4,1,0,page,palette) || !portrait_queue_place(0x2d1))
                return 1;
            steps=160;
        } else if (i>=57) {
            if (!portrait_open(7,-1,0x0c,0,page,palette)) return 1;
            /* Interrupt each position within the first blink strip. */
            steps=i==57 ? 280 : 2*(i-58);
        } else if (i<6 ? !portrait_open(13,-1,0x13,0,page,palette)
                       : !portrait_troop(i-5,1,0,page,palette)) return 1;
        for (unsigned step=0;step<=steps;++step) {
            if (voice_step(step*40,page,palette)<0) return 1;
            uint16_t seed=random_masked_state();
            fwrite(&seed,2,1,stdout);
            fwrite(page,1,320*152,stdout);
        }
        if (!portrait_align(page)) return 1;
        uint16_t seed=random_masked_state();
        fwrite(&seed,2,1,stdout);
        fwrite(page,1,320*152,stdout);
    }
    portrait_close();
    game_shutdown();
    return ferror(stdout)!=0;
}

static int caption_case(unsigned kind,const char *s)
{
    static unsigned speaker;
    uint16_t size=(uint16_t)strlen(s);
    memset(page,0,sizeof page);
    ui.opening=(uint8_t)(kind==1);
    session.display_flags=(uint8_t)(kind==2 || kind==3);
    ui.caption.flags=ui.caption.handler=ui.viewport.flags=0;
    world.current_view=0;
    if (kind==2 || kind==3)
        for (int y=6;y<(kind==2 ? 33 : 71);++y) memset(page+320*y+78,251,153);
    switch (kind) {
    case 0: if (!text_subtitles(page,s,240)) return 1; break;
    case 1: text_caption(page,s); break;
    case 2: text_march(page,78,8,s); break;
    case 3: text_report(page,78,8,s); break;
    case 4: {
        unsigned left=balloon_left[speaker++%18];
        int roll=-1;
        static const uint16_t margins[4]={40,16,16,16}; /* 19F6A */
        memcpy(&session.margin_left,margins,sizeof margins);
        if (!text_balloon(page,s,left,&roll)) return 1;
        uint16_t seed=random_masked_state();
        memcpy(&session.margin_left,margins,sizeof margins);
        if (!text_balloon(snapshot,s,left,&roll) ||
            memcmp(page,snapshot,sizeof page) || random_masked_state()!=seed) return 1;
        break;
    }
    }
    putchar((int)kind);
    /* DS immediately after 18B1B, before 18B78 centres the lines. */
    fwrite(&session.phrase_shown,2,1,stdout);
    fwrite(&session.margin_left,8,1,stdout);
    fwrite(&session.phrase_height,12,1,stdout);
    fwrite(&ui.caption.bounds,8,1,stdout);
    fwrite(&ui.caption.flags,2,1,stdout);
    fwrite(&ui.caption.handler,2,1,stdout);
    fwrite(&ui.viewport.flags,2,1,stdout);
    fwrite(&size,2,1,stdout);
    fwrite(s,1,size,stdout);
    fwrite(page,1,sizeof page,stdout);
    if (kind==4) {
        uint16_t seed=random_masked_state();
        fwrite(&seed,2,1,stdout);
    }
    return ferror(stdout)!=0;
}

/* Input for tools/check_caption.py, with the phrase fields already expanded. */
static int caption_trace(int all_balloons)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!game_init(42) || !state_init()) return 1;
    const char *files[]={"DNVGA.HSQ","DNCHAR.BIN","DNCHAR2.BIN","ICONES.HSQ"};
    for (unsigned i=0;i<sizeof files/sizeof *files;++i) {
        size_t size;
        uint8_t *file=archive_load(files[i],&size);
        if (!file || size>65535) { free(file); return 1; }
        uint16_t length=(uint16_t)size;
        fwrite(&length,2,1,stdout);
        fwrite(file,1,size,stdout);
        free(file);
    }
    for (unsigned cause=2;cause<=7;++cause) {
        if (cause==5) continue;
        size_t size;
        unsigned actor=defeat_portraits[cause-2];
        uint8_t *face=archive_load(resource_name(actor+2),&size);
        if (!face || size>65535) { free(face); return 1; }
        uint16_t bytes=(uint16_t)size;
        fwrite(&bytes,2,1,stdout);
        fwrite(face,1,size,stdout);
        free(face);
    }
    /* 10DCA..10DE5. Supply the DOS runner with each unexpanded bank.
       Use a nonzero backdrop to catch accidental clears around the text. */
    for (unsigned language=0;language<7;++language) {
        char name[24],s[512];
        size_t size;
        if (!text_language(language)) return 1;
        sprintf(name,"COMMAND%u.HSQ",language+1);
        uint8_t *bank=archive_load(name,&size);
        if (!bank || size>65535) { free(bank); return 1; }
        uint16_t length=(uint16_t)size;
        fwrite(&length,2,1,stdout);
        fwrite(bank,1,length,stdout);
        free(bank);
        for (unsigned cause=2;cause<=7;++cause) {
            if (cause==5) continue;
            if (text_read(0,186+cause,0,s,sizeof s)!=1) return 1;
            memset(page,37,sizeof page);
            text_obituary(page,s);
            memset(palette,0,sizeof palette);
            if (!portrait_obituary_frame(page) ||
                !portrait_obituary(defeat_portraits[cause-2],page,palette)) return 1;
            fwrite(page,1,sizeof page,stdout);
            for (int i=0;i<256;++i)
                for (int shift=18;shift>=2;shift-=8) putchar((palette[i]>>shift)&63);
        }
    }
    const char *cases[]={"A","A  B\nC","A\001B\001C","A\006BC DEF\010 GHI",
        "First row\n\nLast row","A few more words to fill the first row with a long last word."};
    for (unsigned k=0;k<5;++k)
        for (unsigned i=0;i<sizeof cases/sizeof *cases;++i)
            if (caption_case(k,cases[i])) return 1;
    for (unsigned language=0;language<7;++language) {
        char s[1024];
        if (!text_language(language)) return 1;
        putchar(255); /* The following caption records use a new font bank. */
        putchar(language+1);
        for (unsigned i=280;i<=287;++i)
            if (!text_read(0,i,0,s,sizeof s) || caption_case(1,s)) return 1;
        for (unsigned i=84;i<=85;++i)
            if (!text_read(0,i,0,s,sizeof s) || caption_case(2,s)) return 1;
        for (unsigned i=1;i<=54;i+=3) {
            if (!text_read(1,i,0,s,sizeof s) || caption_case(0,s)) return 1;
            if (!all_balloons && caption_case(4,s)) return 1;
        }
        if (all_balloons) {
            for (unsigned bank=1;bank<=2;++bank)
                for (unsigned id=1;id<=(bank==1 ? 479u : 470u);++id) {
                    unsigned section=0;
                    int more;
                    do {
                        more=text_read(bank,id,section++,s,sizeof s);
                        if (!more || caption_case(4,s)) return 1;
                    } while (more==2);
                }
        }
    }
    return 0;
}

static uint32_t page_hash(void)
{
    uint32_t hash=2166136261u;
    for (size_t i=0;i<sizeof page;++i) hash=(hash^page[i])*16777619u;
    return hash;
}

int main(int argc,char **argv)
{
    char s[1024];
    CHECK(archive_open("data/DUNE.DAT") && text_init());
    if (argc==2 && !strcmp(argv[1],"--caption-trace")) return caption_trace(0);
    if (argc==2 && !strcmp(argv[1],"--all-balloons")) return caption_trace(1);
    if (argc==2 && !strcmp(argv[1],"--speech-trace")) {
        int result=speech_trace();
        text_close();
        archive_close();
        return result;
    }
    /* 18B11 and 19025, captured independently with check_caption.py. */
    CHECK(text_subtitles(page,"A  B\nC",240) && page_hash()==0x5370d405);
    CHECK(text_subtitles(page,"A few more words to fill the first row with a long last word.",240));
    CHECK(page_hash()==0xd7550347);
    memset(page,0,sizeof page);
    CHECK(text_read(0,280,0,s,sizeof s));
    text_caption(page,s);
    CHECK(page_hash()==0xd0481653);
    {
        static uint8_t view[64000];
        for (int i=0;i<64000;++i) view[i]=(uint8_t)(i%251), page[i]=0;
        portrait_background(page,view,-1,0);
        portrait_background(page,view,241,0);
        for (int i=0;i<64000;++i) CHECK(!page[i]);
        portrait_background(page,view,240,113);
        for (int y=0;y<152;++y)
            for (int x=0;x<320;++x)
                CHECK(page[320*y+x]==((113+y/4)*320+240+x/4)%251);
        for (int i=320*152;i<64000;++i) CHECK(!page[i]);
    }
    memset(page,0,sizeof page);
    CHECK(text_read(0,120,0,s,sizeof s)==1 && !strcmp(s,"DUKE LETO ATREIDES"));
    CHECK(text_read(1,54,0,s,sizeof s)==1 && strstr(s,"Carthag-Tuek"));
    CHECK(text_read(1,23,0,s,sizeof s)==2);
    CHECK(text_read(1,23,1,s,sizeof s)==2);
    CHECK(text_read(1,23,2,s,sizeof s)==1);
    CHECK(!text_read(0,334,0,s,sizeof s));
    CHECK(!text_read(1,54,0,s,5));
    world.days_late=7;
    CHECK(text_read(2,165,0,s,sizeof s) && strstr(s,"7 days"));
    world.spice_stockpile=3456;
    CHECK(text_read(0,48,0,s,sizeof s) && strstr(s,"34560 kgs"));
    world.place_name_id=120;
    CHECK(text_read(2,23,0,s,sizeof s) && strstr(s,"DUKE LETO ATREIDES"));
    world.place_name_id=0;
    for (unsigned bank=1; bank<=2; ++bank) {
        for (unsigned n=1; n<=(bank==1 ? 479u : 470u); ++n) {
            unsigned section = 0;
            int more;
            do {
                more = text_read(bank,n,section++,s,sizeof s);
                if (!more) printf("bank %u phrase %u\n",bank,n);
                CHECK(more);
                text_caption(page,s);
            } while (more==2);
        }
    }
    for (unsigned language=0;language<7;++language) {
        CHECK(text_language(language));
        for (unsigned bank=1;bank<=2;++bank)
            for (unsigned n=1;n<=(bank==1 ? 479u : 470u);++n) {
                unsigned section=0;
                int result;
                do {
                    result=text_read(bank,n,section++,s,sizeof s);
                    CHECK(result && text_subtitles(page,s,240));
                    CHECK(!memchr(page+152*320,15,48*320));
                } while (result==2);
            }
    }
    CHECK(text_language(0));
    CHECK(text_subtitles(page,"A",240));
    CHECK(memchr(page+136*320+16,15,8*320));
    CHECK(memchr(page+135*320+16,240,10*320));
    CHECK(!memchr(page,15,136*320));
    int roll=0;
    CHECK(text_balloon(page,"A",96,&roll));
    CHECK(page[14*320+96]==250);
    CHECK(memchr(page+14*320,240,72*320));
    CHECK(game_init(42) && state_init());
    for (int actor=0;actor<17;++actor) {
        palette[0]=0x123456;
        if (!portrait_open(actor,-1,1,0,page,palette)) {
            printf("actor %d failed\n",actor);
            return 1;
        }
        CHECK(palette[0]==0x123456);
        CHECK(hud_draw(page,palette,0,10) && palette[0]==0);
        /* 1D741 restores the compass inset with the HUD's own black. */
        CHECK(memchr(page+320*170+255,240,40));
        CHECK(!memchr(page+320*170+255,0,40));
        unsigned panel[16];
        for (int i=0;i<16;++i) palette[240+i]=0x123450+i;
        memcpy(panel,palette+240,sizeof panel);
        if (actor<2) CHECK(test_voice_active());
        portrait_caption(page,palette,"A",0);
        for (unsigned t=0;test_voice_active() && t<60000;t+=40) {
            if (voice_step(t,page,palette)<0) {
                printf("actor %d failed cue at %u\n",actor,t);
                return 1;
            }
            CHECK(!palette[0] && !memcmp(panel,palette+240,sizeof panel));
        }
        CHECK(memchr(page+136*320+16,15,8*320));
    }
    /* IDs 1 and 4 share FRM2 but use different faces. ID 52 wraps. */
    memset(page,0,sizeof page);
    CHECK(portrait_troop(1,0,0,page,palette));
    memcpy(snapshot,page,sizeof page);
    memset(page,0,sizeof page);
    CHECK(portrait_troop(4,0,0,page,palette) && memcmp(snapshot,page,sizeof page));
    memset(page,0,sizeof page);
    CHECK(portrait_troop(52,0,0,page,palette) && !memcmp(snapshot,page,sizeof page));
    for (unsigned id=1;id<=67;++id) {
        CHECK(portrait_troop(id,1,0,page,palette));
        for (unsigned ms=0;ms<2000;ms+=40) CHECK(voice_step(ms,page,palette)>=0);
    }
    memset(page,0,sizeof page);
    CHECK(portrait_open(9,-1,0,0,page,palette));
    CHECK(page[80*320+77]);
    memcpy(snapshot,page,sizeof page);
    CHECK(portrait_position(82,0,page,palette));
    for (int y=0;y<152;++y) {
        CHECK(!memcmp(page+320*y+82,snapshot+320*y,154));
        for (int x=0;x<82;++x) CHECK(!page[320*y+x]);
    }
    portrait_caption(page,palette,"A",1);
    portrait_caption(page,palette,NULL,2);
    CHECK(portrait_position(0,0,page,palette));
    CHECK(!memcmp(page,snapshot,sizeof page));
    /* PAUL.HSQ frame 02 03 00. Only the eye openings should expose
       the eye strip (base 64), never the bridge of the nose (base 31). */
    memset(page,0,sizeof page);
    CHECK(portrait_open(17,-1,0,0,page,palette));
    CHECK(page[59*320+143]>64 && page[59*320+143]<=79);
    CHECK(page[59*320+176]>64 && page[59*320+176]<=79);
    for (int y=57;y<=60;++y)
        CHECK(page[y*320+160]>31 && page[y*320+160]<=46);
    portrait_close();
    CHECK(!report_mouths());
    CHECK(!animated_portraits());
    text_close();
    archive_close();
    return 0;
}

