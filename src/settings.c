/* Port: DUNE.CFG, the mixer panel and music menu settings between runs.
   DOS has no settings file; its only file create (1F27C) writes the save
   slots from 1B3AD. A text file of key=value lines:

     speech_volume=255   ui.volume[0], 288E
     music_volume=238    ui.volume[1]
     duck_volume=128     ui.volume[2], music during speech
     speech_pan=120      ui.pan[0..2], 28A6, 0..240
     music_pan=120
     duck_pan=120
     language=0          CEEB, 0..6
     captions=0          28E7, 0 subtitles, 1 balloons, 2 none
     music=relative      3810 and 2943 bit 10h: relative, sequential,
                         shuffle or off
     enhancements=0      Port: enhancement, enhance.h. 1 turns on the
                         port's optional additions; F2 in the game
                         writes its choice here, --enhanced does not

   Unknown keys and out-of-range values are ignored. */
#include "settings.h"
#include "mixer.h"
#include "music.h"
#include "save_files.h"
#include "state.h"
#include "init.h"
#include "enhance.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char path[SAVE_PATH_SIZE];
static int loaded, captions=-1, order=-1;

static const char *const volume_keys[3]={"speech_volume","music_volume","duck_volume"};
static const char *const pan_keys[3]={"speech_pan","music_pan","duck_pan"};
static const char *const orders[]={"relative","sequential",NULL,"shuffle","off"};

int settings_open(const char *data_path)
{
    char directory[SAVE_PATH_SIZE];
    path[0]=0;
    loaded=0;
    if (!save_directory_open(data_path,directory)) return 0;
    if (strlen(directory)+sizeof "/dune.cfg">sizeof path) return 0;
    sprintf(path,"%s/dune.cfg",directory);
    return 1;
}

void settings_close(void)
{
    path[0]=0;
    loaded=0;
}

static int number(const char *value,long max,long *out)
{
    char *end;
    long n=strtol(value,&end,10);
    if (end==value || *end || n<0 || n>max) return 0;
    *out=n;
    return 1;
}

static void apply(const char *key,const char *value)
{
    long n;
    for (int i=0;i<3;++i) {
        if (!strcmp(key,volume_keys[i]) && number(value,255,&n)) ui.volume[i].level=(uint8_t)n;
        if (!strcmp(key,pan_keys[i]) && number(value,240,&n)) ui.pan[i].level=(uint8_t)n;
    }
    /* 1E4AD's FRA..DUT flags take precedence over the file. */
    if (!strcmp(key,"language") && number(value,6,&n) && !(launch_options.system&0x1c))
        runtime.language=(uint8_t)n;
    if (!strcmp(key,"captions") && number(value,MIXER_NO_SUBTITLES,&n)) captions=(int)n;
    if (!strcmp(key,"music"))
        for (int i=0;i<(int)(sizeof orders/sizeof *orders);++i)
            if (orders[i] && !strcmp(value,orders[i])) order=i;
    if (!strcmp(key,"enhancements") && number(value,1,&n)) enhancements_configure((int)n); /* Port: enhancement */
}

void settings_load(void)
{
    loaded=0;
    captions=order=-1;
    if (!path[0]) return;
    enhancements_configure(0);                        /* Port: enhancement */
    FILE *file=fopen(path,"r");
    if (!file) return;
    char line[128];
    while (fgets(line,sizeof line,file)) {
        line[strcspn(line,"\r\n")]=0;
        char *value=strchr(line,'=');
        if (!value) continue;
        *value++=0;
        apply(line,value);
    }
    fclose(file);
    loaded=1;
    if (order==MUSIC_OFF) ui.audio_flags|=0x10;
    set_speech_volume();                              /* as 1E789 */
    set_music_volume();                               /* as 1E7E8 */
}

int settings_restore(void)
{
    if (!loaded) return -1;
    if (captions>=0) ui.captions=ui.saved_captions=(uint8_t)captions;
    if (order<0 || order==MUSIC_RELATIVE) return -1;
    return order;
}

void settings_save(void)
{
    if (!path[0]) return;
    char text[512];
    int n=0;
    for (int i=0;i<3;++i)
        n+=snprintf(text+n,sizeof text-n,"%s=%u\r\n",volume_keys[i],ui.volume[i].level);
    for (int i=0;i<3;++i)
        n+=snprintf(text+n,sizeof text-n,"%s=%u\r\n",pan_keys[i],ui.pan[i].level);
    unsigned mode=(ui.audio_flags&0x10) ? MUSIC_OFF : !(ui.music_mode&1) ? MUSIC_RELATIVE :
                  (ui.music_mode&2) ? MUSIC_SHUFFLE : MUSIC_SEQUENTIAL;
    n+=snprintf(text+n,sizeof text-n,"language=%u\r\ncaptions=%u\r\nmusic=%s\r\n",
                runtime.language,ui.captions,orders[mode]);
    n+=snprintf(text+n,sizeof text-n,"enhancements=%d\r\n",enhancements_configured()); /* Port: enhancement */
    if (n>0 && (size_t)n<sizeof text && save_file_replace(path,text,(size_t)n)) {
        /* The next new game in this run restores what was just written. */
        captions=ui.captions;
        order=(int)mode;
        loaded=1;
    }
}

/* Port: enhancement. F2 rewrites only the enhancements= line: before the
   game starts settings_restore has not yet put the file's captions and
   music in ui, so settings_save would write the defaults over them. */
int settings_save_enhancements(void)
{
    if (!path[0]) return 0;
    char text[1024], line[128];
    int n=0;
    FILE *file=fopen(path,"r");
    if (file) {
        while (fgets(line,sizeof line,file)) {
            line[strcspn(line,"\r\n")]=0;
            if (!line[0] || !strncmp(line,"enhancements=",13)) continue;
            int length=snprintf(text+n,sizeof text-n,"%s\r\n",line);
            if (length<0 || (size_t)length>=sizeof text-n) break;
            n+=length;
        }
        fclose(file);
    }
    int length=snprintf(text+n,sizeof text-n,"enhancements=%d\r\n",enhancements_configured());
    if (length<0 || (size_t)length>=sizeof text-n) return 0;
    return save_file_replace(path,text,(size_t)(n+length));
}
