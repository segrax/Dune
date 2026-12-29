#ifndef DUNE_ENHANCE_H
#define DUNE_ENHANCE_H

/* Port: enhancement. The port's optional additions to the DOS game, all
   off unless dune.cfg has enhancements=1, the command line has
   --enhanced (or /enhanced), or F2 turns them on in the game. The tests
   and probes never turn them on, and with them off the game is DOS's.
   Each addition checks enhancements_enabled():

     map_zoom_win.c   the wheel zooms the strategy map; drags and arrows pan it;
                      a left drag boxes a group of troops to send together
     map_wide.c       the planet around the map, zoomed out

   dune.cfg's enhancements= is the last F2 choice: --enhanced turns them
   on for the run only, and only F2 changes the saved value. */
void enhancements_configure(int on);       /* dune.cfg's enhancements= */
int enhancements_configured(void);         /* the value to save */
void enhancements_command_line(int on);    /* --enhanced */
int enhancements_enabled(void);
/* F2: flips the state, which becomes the value to save. Returns it. */
int enhancements_toggle(void);

#endif
