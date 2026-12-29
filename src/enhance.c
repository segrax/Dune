/* Port: enhancement. The switch of the port's optional additions; see
   enhance.h. One runtime state, ENABLED, which every addition reads, and
   SAVED, the value dune.cfg keeps. dune.cfg sets both; --enhanced forces
   ENABLED on for the session without touching SAVED; F2 flips ENABLED,
   makes SAVED the same and ends the command line's force. So the file
   only changes through F2, and settings_save writes SAVED. */
#include "enhance.h"

static int enabled, saved, commanded;

void enhancements_configure(int on)
{
    saved=on!=0;
    enabled=saved || commanded;
}

int enhancements_configured(void)
{
    return saved;
}

void enhancements_command_line(int on)
{
    commanded=on!=0;
    enabled=saved || commanded;
}

int enhancements_enabled(void)
{
    return enabled;
}

int enhancements_toggle(void)
{
    enabled=!enabled;
    saved=enabled;
    commanded=0;
    return enabled;
}
