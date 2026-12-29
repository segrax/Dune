/* timegame.c with entry points for simcall_probe.c. */
#include "../src/timegame.c"
#include "simcall.h"

void call_update_day(void) { update_day(); }
void call_grow_flagged_troops(void) { grow_flagged_troops(); }

/* Run 1DA25 or 1DA5F as if called from the callback at the given index of
   1D9D2, whose frame (saved si and cx) sits at DS:frame in the DOS run. */
void call_in_dispatch(int add, uint16_t period, uint16_t handler, uint16_t frame,
                      unsigned *index, unsigned *remaining)
{
    runtime.callbacks.frame = frame;
    dispatch_frame.index = (int)*index;
    dispatch_frame.remaining = *remaining;
    if (add)
        add_timed_callback(period, handler, NULL);
    else
        remove_timed_callback(handler);
    *index = (unsigned)dispatch_frame.index;
    *remaining = dispatch_frame.remaining;
}

/* 1D9D2 on entries whose DOS handlers are a bare RET: no native callbacks. */
void call_dispatch(void)
{
    memset(callbacks, 0, sizeof callbacks);
    dispatch_timed_callbacks();
}
