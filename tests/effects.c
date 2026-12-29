#include "archive.h"
#include "effects.h"
#include "init.h"
#include "speech.h"
#include "state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init()) return 1;
    Effect e={0};
    speech_state.buffer=malloc(VOICE_BUFFER);
    if (!speech_state.buffer) return 1;
    int ok=!effect_load(&e,0) && !effect_load(&e,11);
    for (unsigned i=1; i<=10; ++i) {
        if (!effect_load(&e,i)) return 1;
        const EffectLoop *first=e.loops;
        printf("SN%X %zu samples, %u loops\n",i,e.length,e.loop_count);
        unsigned count=i==6 ? 2 : (i==1 || i==3 || i==5 || i==7 || i==8 || i==10);
        if (!e.length || e.loop_count!=count) return 1;
        size_t end=0, full=e.length;
        for (unsigned j=0;j<e.loop_count;++j) {
            const EffectLoop *loop=&e.loops[j];
            if (loop->start<end || loop->end<=loop->start || loop->end>e.length) return 1;
            end=loop->end;
            if (loop->passes) full+=(loop->passes-1)*(loop->end-loop->start);
        }
        if (i==1 && (!first->start || first->end==e.length)) ok=0;
        if (i==6 && (e.pcm[0]!=128 || full!=376379 || first->passes!=31 ||
            first->end!=6619 || e.loops[1].start!=6619 || e.loops[1].end!=31280 ||
            e.loops[1].passes!=6)) ok=0;
        if (i==7 && (e.pcm[0]!=141 || first->passes!=11 || full!=318794)) ok=0;
        if (i==8 && (first->passes!=11 || first->start || full!=248518)) ok=0;
        /* The host decodes the same samples from the 3811 block 1ABE9 fills. */
        load_sound_effect((uint8_t)i);
        const Effect *r=effect_resident(i);
        if (!r || r->length!=e.length || r->loop_count!=e.loop_count ||
            memcmp(r->pcm,e.pcm,e.length) || memcmp(r->loops,e.loops,sizeof e.loops)) ok=0;
    }
    effect_free(&e);
    effect_discard();
    free(speech_state.buffer);
    speech_state.buffer=NULL;
    if (e.pcm || e.length || e.loop_count) ok=0;
    game_shutdown();
    archive_close();
    return !ok;
}
