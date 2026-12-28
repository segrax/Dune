#include "effects.h"
#include "archive.h"
#include "speech.h"
#include "state.h"

#include <stdlib.h>
#include <string.h>

static unsigned word(const uint8_t *p)
{
    return p[0] | p[1]<<8;
}

void effect_free(Effect *effect)
{
    if (!effect) return;
    free(effect->pcm);
    memset(effect,0,sizeof *effect);
}

/* 14D3F. The equipment check has already selected the static image. */
unsigned effect_exterior(void)
{
    if (world.battle) return EFFECT_ATTACK; /* 10B1C, 1AB15 */
    return world.mode!=128 && world.harvester_visible &&
           world.site<=session.working_harvesters ? EFFECT_EXTERIOR : 0;
}

/* Creative 4-bit ADPCM, used by both sound blocks in SN7. Each
   starts with an unsigned reference sample and resets adaptation. */
static uint8_t *unpack_adpcm(const uint8_t *src, size_t size)
{
    uint8_t *out=malloc(2*size-1);
    if (!out) return NULL;
    int level=out[0]=src[0];
    unsigned step=0;
    for (size_t i=1; i<size*2-1; ++i) {
        unsigned code=src[(i+1)/2]>>((i&1)*4);
        unsigned magnitude=code&7;
        int delta=((2*magnitude+1)<<step)>>1;
        level+=(code&8) ? -delta : delta;
        if (level<0) level=0;
        if (level>255) level=255;
        out[i]=(uint8_t)level;
        if (magnitude>=5 && step<3) ++step;
        else if (!magnitude && step) --step;
    }
    return out;
}

static int reserve(Effect *effect, size_t extra)
{
    if (extra>8*1024*1024-effect->length) return 0;
    uint8_t *p=realloc(effect->pcm,effect->length+extra);
    if (!p) return 0;
    effect->pcm=p;
    return 1;
}

/* The VOC time constant stores the sample period in microseconds,
   including for silence blocks. Keep the exact period across a block. */
static int append(Effect *effect, const uint8_t *src, size_t n, unsigned period)
{
    uint64_t scale=(uint64_t)period*EFFECT_RATE;
    size_t count=(size_t)((scale*n+500000)/1000000);
    if (!count || !reserve(effect,count)) return 0;
    uint8_t *dst=effect->pcm+effect->length;
    if (!src) {
        memset(dst,128,count);
    } else {
        for (size_t i=0; i<count; ++i) {
            uint64_t pos=(uint64_t)i*1000000;
            size_t j=(size_t)(pos/scale);
            unsigned a=src[j], b=j+1<n ? src[j+1] : a;
            uint64_t frac=pos%scale;
            dst[i]=(uint8_t)((a*(scale-frac)+b*frac+scale/2)/scale);
        }
    }
    effect->length+=count;
    return 1;
}

/* The VOC blocks from pos, as DNSBP's 3991 walks them. */
static int decode(Effect *effect, const uint8_t *data, size_t pos, size_t size)
{
    size_t start=0;
    int repeats=-1;
    while (pos<size) {
        unsigned type=data[pos++];
        if (!type) return repeats<0 && effect->length;
        if (size-pos<3) return 0;
        size_t n=word(data+pos)+(data[pos+2]<<16);
        pos+=3;
        if (n>size-pos) return 0;
        const uint8_t *p=data+pos;
        pos+=n;
        switch (type) {
        case 1: {
            if (n<=2 || p[1]>1) return 0;
            uint8_t *decoded=NULL;
            if (p[1]) {
                decoded=unpack_adpcm(p+2,n-2);
                if (!decoded) return 0;
            }
            int ok=append(effect,decoded ? decoded : p+2,decoded ? 2*(n-2)-1 : n-2,256-p[0]);
            free(decoded);
            if (!ok) return 0;
            break;
        }
        case 3:
            if (n!=3 || !append(effect,NULL,word(p)+1,256-p[2])) return 0;
            break;
        case 6:
            if (n!=2 || repeats>=0) return 0;
            repeats=word(p);
            start=effect->length;
            break;
        case 7: {
            size_t length=effect->length-start;
            if (n || repeats<0 || !length) return 0;
            /* 1483C, 14813 and 1493E break even finite repeats. */
            if (effect->loop_count==EFFECT_MAX_LOOPS) return 0;
            EffectLoop *loop=&effect->loops[effect->loop_count++];
            loop->start=start;
            loop->end=effect->length;
            loop->passes=repeats==65535 ? 0 : (unsigned)repeats+1;
            repeats=-1;
            break;
        }
        default: return 0;
        }
    }
    return 0;
}

/* 1ABE9 requests resource AEh plus the one-based effect number.
   The descriptors at DS 376B use both HSQ and plain VOC files. */
int effect_load(Effect *effect, unsigned id)
{
    if (!effect || !id || id>10) return 0;
    const char *name=resource_files[0xae+id].name;
    if (memcmp(name,"SN",2) || name[7]) return 0;
    size_t size;
    uint8_t *data=archive_load(name,&size);
    Effect next={0};
    int ok=data && size>=26 && !memcmp(data,"Creative Voice File\x1a",20) &&
           word(data+20)>=26 && decode(&next,data,word(data+20),size);
    free(data);
    if (!ok) {
        effect_free(&next);
        return 0;
    }
    effect_free(effect);
    *effect=next;
    return 1;
}

/* 376A. The digital driver shares one resident effect with speech.
   Port: the host's decode of the VOC blocks 1ABE9 left in the 3811
   block, cached with its loop boundaries until another effect or speech
   takes the shared channel. */
static Effect resident;
static unsigned resident_id;

void effect_discard(void)
{
    effect_free(&resident);
    resident_id=0;
}

const Effect *effect_resident(unsigned id)
{
    if (!id) return NULL;
    if (resident_id!=id) {
        const SpeechState *s=&speech_state;
        const VoiceBlock *block=&s->block[0];
        if (!s->buffer || block->offset>=VOICE_BUFFER) return NULL;
        size_t end=(size_t)block->offset+block->length;
        if (end>VOICE_BUFFER) end=VOICE_BUFFER;
        Effect next={0};
        effect_free(&resident);
        resident_id=0;
        if (!decode(&next,s->buffer,block->offset,end)) {
            effect_free(&next);
            return NULL;
        }
        resident=next;
        resident_id=id;
    }
    return &resident;
}
