#include "adlib.h"
#include "archive.h"
#include <stdlib.h>
#include <string.h>

/* DNADP.HSQ is assembled at 100h. Comments use file offsets. Its
   frequency, operator and bend tables come from the supplied driver. */
enum { CHANNELS=9, PATCH_SIZE=40 };

typedef struct {
    uint16_t delay, next;
} Stream;

typedef struct {
    uint8_t program, key, bend, transpose, slide, length, remaining, position;
    uint8_t levels[2], current[2], velocity[2], expression[2];
    uint8_t feedback, feedback_now, velocity_fb, expression_fb;
    uint16_t frequency;
} Channel;

static const uint8_t *song;
static uint8_t tables[0x9a];
static size_t length, instruments;
static Stream streams[CHANNELS], saved[CHANNELS];
static uint16_t starts[CHANNELS];
static Channel channels[CHANNELS];
static uint16_t timer, measure, beats, repeats;
static uint8_t once;
static int playing;
static void (*output)(unsigned,unsigned);

static unsigned word(const uint8_t *p)
{
    return p[0] | p[1]<<8;
}

/* 098F. The two writes share the channel number. */
static void frequency(unsigned i, unsigned value)
{
    output(0xa0+i,value&255);
    output(0xb0+i,(value>>8)&255);
}

/* 081B. Release channels in descending order. */
static void release_keys(void)
{
    for (int i=CHANNELS-1;i>=0;--i)
        frequency(i,channels[i].frequency);
}

/* 01FE, less the status byte that fm.c keeps. Port: an idle chip is
   not released again. */
void adlib_stop(void)
{
    if (playing) release_keys();
    playing=0;
}

/* 029C. The song ends after its next pass. */
void adlib_finish(void)
{
    once=1;
}

/* 07E1. A stream position always points past the current delay. */
static int delay(Stream *s, size_t p)
{
    unsigned n=0;
    for (unsigned k=0;k<4 && p<instruments;++k) {
        unsigned v=song[p++];
        n=(n<<7)|(v&127);
        if (!(v&128)) {
            s->next=(uint16_t)p;
            s->delay=(uint16_t)(n>65535 ? 65535 : n);
            return 1;
        }
    }
    return 0;
}

/* 04AA and 08AB. A patch has two 13-byte operators and additional
   fields controlling velocity, expression, slide and pitch bend. */
static int program(unsigned i,unsigned index)
{
    Channel *c=channels+i;
    size_t offset=instruments+PATCH_SIZE*index;
    if (offset+PATCH_SIZE>length) return 0;
    if (c->program==index) return 1;
    const uint8_t *p=song+offset;
    c->program=(uint8_t)index;
    c->bend=p[33];
    c->transpose=p[34];
    c->length=p[35];
    c->slide=p[36];
    c->remaining=0;
    c->velocity_fb=p[32];
    c->expression_fb=p[27];
    c->feedback_now=c->feedback=(uint8_t)((p[4]<<1)|(~p[14]&1));
    output(0xc0+i,c->feedback&15);
    for (unsigned j=0;j<2;++j) {
        const uint8_t *op=p+2+13*j;
        unsigned r=tables[0x35+i*2+j];
        c->levels[j]=(uint8_t)((op[0]<<6)|op[8]);
        c->velocity[j]=p[30+j];
        c->expression[j]=p[38+j];
        output(0xe0+r,p[28+j]&3);
        output(0x40+r,c->levels[j]);
        output(0x60+r,((op[3]&15)<<4)|(op[6]&15));
        output(0x80+r,((op[4]&15)<<4)|(op[7]&15));
        output(0x20+r,((op[9]&1)<<7)|((op[10]&1)<<6)|((op[5]&1)<<5)|
                      ((op[11]&1)<<4)|(op[1]&15));
    }
    return 1;
}

static unsigned scale(unsigned value,int8_t amount,int shift)
{
    if (amount<0) {
        amount=(int8_t)-amount;
        value=(uint8_t)(128-value);
    }
    return value>>((shift-amount)&31);
}

/* 05A8 and 0640. Velocity increases the original attenuation.
   Expression subtracts from that cached result. */
static void levels(unsigned i,unsigned value,int expression)
{
    Channel *c=channels+i;
    if (!expression) value=(uint8_t)(128-value);
    for (int j=0;j<2;++j) {
        unsigned base=expression ? c->current[j] : c->levels[j];
        int8_t amount=(int8_t)(expression ? c->expression[j] : c->velocity[j]);
        if (amount) {
            int delta=(int)scale(value,amount,4);
            int n=(base&63)+(expression ? -delta : delta);
            base=(base&192)|(n<0 ? 0 : n>63 ? 63 : n);
            output(0x40+tables[0x71+9*j+i],base);
        }
        if (!expression) c->current[j]=(uint8_t)base;
    }
    int8_t amount=(int8_t)(expression ? c->expression_fb : c->velocity_fb);
    unsigned fb=expression ? c->feedback_now : c->feedback;
    if (amount) {
        fb=(uint8_t)(fb+(scale(value,amount,6)&254));
        if (fb>15) fb=(fb&15)|14;
        output(0xc0+i,fb);
    }
    if (!expression) c->feedback_now=(uint8_t)fb;
}

/* 06EF. Select one of the driver's two interpolation tables. */
static void pitch(unsigned i,unsigned value)
{
    Channel *c=channels+i;
    if (!c->key) return;
    int down=value<64;
    unsigned d=down ? 64-value : value-64+!c->bend;
    unsigned key=(uint8_t)(c->key-24);
    int octave=(int)(key/12), note=key%12;
    int steps=(int)(d/(c->bend ? 5 : 32));
    note+=down ? -steps : steps;
    if (note<0) {
        note+=12;
        if (--octave<0) octave=note=0;
    } else if (note>=12) {
        note-=12;
        ++octave;
    }
    if (note<0 || note>=12) return;
    unsigned delta=c->bend ? tables[0x90+(note>=6 ? 5 : 0)+d%5]
                           : tables[0x83+!down+note]*(d&31)/32;
    unsigned base=word(tables+0x47+note*2);
    c->frequency=(uint16_t)((down ? base-delta : base+delta)|(octave<<10));
    frequency(i,c->frequency|0x2000);
}

static int restart(void);
static void repeat(void);

/* 056F. Stream zero ends the pass: the last pass stops the driver,
   otherwise the song starts again on the same tick. */
static int end_stream(unsigned i)
{
    streams[i].delay=65535;
    if (i) return 1;
    if (!--once) {
        for (unsigned j=0;j<CHANNELS;++j) streams[j].delay=65535;
        adlib_stop();
        return 1;
    }
    if (once&0x80) ++once;
    if (!restart()) return 0;
    repeat();
    --streams[0].delay;
    return 1;
}

/* 03F5. Dispatch through the eight entries at CS:0125. */
static int event(unsigned i)
{
    Stream *s=streams+i;
    Channel *c=channels+i;
    size_t p=s->next;
    if (p>=instruments) return 0;
    unsigned code=song[p++]&0x70;
    if (code==0x70) return end_stream(i);
    if (code==0x20 || code==0x30) return delay(s,p);
    if (p>=instruments) return 0;
    unsigned value=song[p++];
    unsigned velocity=0;
    if (code<=0x10) {
        if (p>=instruments) return 0;
        velocity=song[p++];
    }
    if (!delay(s,p)) return 0;
    switch (code) {
    case 0:
        if (c->key==(uint8_t)(value+c->transpose)) {
            c->key=0;
            frequency(i,c->frequency);
        }
        break;
    case 0x10: {
        levels(i,velocity,0);
        if (c->key) frequency(i,0);
        c->key=(uint8_t)(value+c->transpose);
        c->remaining=c->length;
        c->position=64;
        unsigned key=(uint16_t)(c->key-24);
        if (key>=96) key=0;
        c->frequency=(uint16_t)(word(tables+0x47+2*(key%12))|((key/12)<<10));
        frequency(i,c->frequency|0x2000);
        break;
    }
    case 0x40: return program(i,value);
    case 0x50: levels(i,value,1); break;
    case 0x60: pitch(i,value); break;
    }
    return 1;
}

/* 0344. Every stream starts again, one tick after its first delay. */
static int restart(void)
{
    measure=1;
    beats=96;
    for (unsigned i=0;i<CHANNELS;++i) {
        Stream *s=streams+i;
        s->next=starts[i];
        s->delay=65535;
        if (starts[i]) {
            if (!delay(s,starts[i])) return 0;
            ++s->delay;
        }
    }
    return 1;
}

/* 0453. A repeat saves positions and delays, leaving the currently
   programmed instruments and chip envelopes running. */
static void repeat(void)
{
    if (!repeats) {
        if (measure==word(song+44) && beats==96) {
            memcpy(saved,streams,sizeof saved);
            repeats=(uint16_t)(word(song+48)-1);
        }
    } else if (measure==word(song+46)) {
        --repeats;
        memcpy(streams,saved,sizeof streams);
        measure=(uint16_t)word(song+44);
    }
}

/* 03D3. After the last pass stops the driver, later channels still
   finish their pitch slide. */
static int advance(void)
{
    timer=(uint16_t)(timer+word(song+50));
    repeat();
    for (unsigned i=0;i<CHANNELS;++i) {
        Stream *s=streams+i;
        Channel *c=channels+i;
        if (!--s->delay) {
            while (s->next && !s->delay)
                if (!event(i)) return 0;
        } else if (c->remaining && s->next) {
            --c->remaining;
            c->position+=c->slide;
            pitch(i,c->position);
        }
    }
    if (!--beats) {
        beats=96;
        ++measure;
    }
    return 1;
}

/* 0373. One interrupt per 5 ms. Preserve the fractional timer byte. */
void adlib_position(unsigned *bar,unsigned *left)
{
    *bar=measure;
    *left=beats;
}

int adlib_tick(void)
{
    if (!playing) return 0;
    timer-=256;
    if ((timer&0x8000) && !advance())
        adlib_stop();
    return playing;
}

/* 02B2. Once is 1 for a single pass, 0 to loop. */
int adlib_start(const uint8_t *data,size_t size,void (*write)(unsigned,unsigned),uint8_t pass)
{
    adlib_stop();
    once=pass;
    if (!data || !write || size<52 || size>65535 || !word(data+50)) return 0;
    length=size;
    instruments=word(data);
    if (instruments<52 || instruments+PATCH_SIZE>size || !word(data+2)) return 0;
    size_t bytes;
    uint8_t *driver=archive_load("DNADP.HSQ",&bytes);
    if (!driver) return 0;
    if (bytes>=sizeof tables) memcpy(tables,driver,sizeof tables);
    free(driver);
    if (bytes<sizeof tables) return 0;
    memset(channels,0,sizeof channels);
    song=data;
    for (unsigned i=0;i<CHANNELS;++i) {
        unsigned p=word(song+2+2*i);
        if (p && p<50) return 0;
        starts[i]=(uint16_t)(p ? p+2 : 0);
        channels[i].program=255;
        channels[i].frequency=(uint16_t)word(tables+0x5f+2*i);
    }
    output=write;
    /* 01D8, 081B and 089A. Enable waveforms and reset all operators. */
    output(1,32);
    output(0xbd,0);
    output(8,64);
    for (int i=CHANNELS-1;i>=0;--i) frequency(i,channels[i].frequency);
    for (unsigned i=0;i<18;++i) output(0x80+tables[0x71+i],255);
    if (!restart()) return 0;
    timer=repeats=0;
    playing=1;
    if (!advance()) adlib_stop();
    return playing;
}
