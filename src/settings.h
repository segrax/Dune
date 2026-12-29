#ifndef DUNE_SETTINGS_H
#define DUNE_SETTINGS_H

/* Port: DNCDPRG keeps the mixer and music settings only for the session
   (288E..28E8, 2943, 3810 and CEEB are outside 1B427's save image). The
   port keeps them in DUNE.CFG beside DUNE.DAT. Until settings_open has
   found the folder, load and save do nothing, so the tests never see it. */
int settings_open(const char *data_path);
void settings_close(void);
/* After init_game_data: language (unless the command line chose one),
   faders, knobs and music off. */
void settings_load(void);
/* After 10083 play_new and mixer_default_captions: the speech mode and
   the music order 10019 cleared. Returns the MUSIC_* order for the host
   to start, or -1 for none. */
int settings_restore(void);
/* 1A541 close_options. */
void settings_save(void);
/* Port: enhancement. F2: only the enhancements= line of DUNE.CFG. */
int settings_save_enhancements(void);

#endif
