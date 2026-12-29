/* Test-only binary stream. DOS and the Windows port are little endian. */
#include "dialogue.h"
#include "init.h"
#include "state.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static int tracing;

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar((value>>8)&255);
}

int trace_start(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 0;
#endif
    if (conditions.size>65535 || conditions.count!=713) return 0;
    put_word((unsigned)conditions.size);
    fwrite(conditions.bytes,1,conditions.size,stdout);
    tracing=1;
    return !ferror(stdout);
}

void trace_list_begin(unsigned actor,unsigned group,unsigned cursor,unsigned mask)
{
    if (!tracing) return;
    putchar('L');
    putchar(actor);
    putchar(group);
    putchar(mask);
    put_word(cursor);
    put_word(session.place);
    fwrite(&world,1,sizeof world,stdout);
    fwrite(script_data,1,sizeof script_data,stdout);
}

void trace_list_end(int status,unsigned cursor)
{
    if (!tracing) return;
    putchar(status);
    put_word(cursor);
    put_word(session.place);
    fwrite(&world,1,sizeof world,stdout);
}

/* 1A042 skips the history and read flag while a page is pending. */
void trace_pending_page(const DialogueLine *line)
{
    if (!tracing) return;
    putchar('P');
    putchar(line->actor);
    put_word(line->offset);
    put_word(session.phrase_next);
    put_word(session.next_line);
    put_word(world.history_end);
    putchar(world.dialogue_status);
    putchar(session.end_dialogue);
    fwrite(story_history,1,sizeof story_history,stdout);
}

void trace_history(unsigned actor,unsigned off)
{
    if (!tracing) return;
    putchar('H');
    putchar(actor);
    put_word(off);
    putchar(session.end_dialogue);
    put_word(world.history_end);
    fwrite(script_data+off,1,4,stdout);
    fwrite(story_history,1,sizeof story_history,stdout);
}

void trace_cursor(unsigned next)
{
    if (!tracing) return;
    put_word(next);
    put_word(world.history_end);
    putchar(world.dialogue_status);
    putchar(session.end_dialogue);
    fwrite(story_history,1,sizeof story_history,stdout);
}

/* Capture the actual campaign input for every expression, including
   expressions outside the current speaker's lists. */
int trace_action(unsigned action)
{
    uint16_t values[713];
    for (unsigned i=0;i<713;++i)
        if (!dialogue_condition(i+1,values+i)) return 0;
    putchar('A');
    put_word(action);
    fwrite(&world,1,257,stdout);
    fwrite(values,1,sizeof values,stdout);
    return !ferror(stdout);
}
