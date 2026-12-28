#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include "fm.h"
#include "music.h"

/* Render on the game thread so archive reads and scene changes are
   serialized. The waveOut queue clocks the driver independently of WM_TIMER. */
enum { BLOCKS=6, TICKS=3 };
static HWAVEOUT device;
static WAVEHDR headers[BLOCKS];
static int16_t samples[BLOCKS][TICKS*FM_FRAMES*2];
static unsigned next;
static int suspended;

void fm_flush(void)
{
    if (!device) return;
    waveOutReset(device);
    next=0;
    suspended=0;
}

void fm_close(void)
{
    if (!device) return;
    fm_flush();
    for (int i=0;i<BLOCKS;++i)
        if (headers[i].dwFlags&WHDR_PREPARED)
            waveOutUnprepareHeader(device,&headers[i],sizeof(WAVEHDR));
    waveOutClose(device);
    device=NULL;
}

int fm_open(void)
{
    WAVEFORMATEX format={WAVE_FORMAT_PCM,2,FM_RATE,FM_RATE*4,4,16,0};
    if (waveOutOpen(&device,WAVE_MAPPER,&format,0,0,CALLBACK_NULL)) {
        device=NULL;
        return 0;
    }
    ZeroMemory(headers,sizeof headers);
    for (int i=0;i<BLOCKS;++i) {
        headers[i].lpData=(char *)samples[i];
        headers[i].dwBufferLength=sizeof samples[i];
        if (waveOutPrepareHeader(device,&headers[i],sizeof(WAVEHDR))) {
            fm_close();
            return 0;
        }
    }
    return 1;
}

void fm_pump(int paused)
{
    if (!device) return;
    if (paused!=suspended) {
        if (paused) waveOutPause(device);
        else waveOutRestart(device);
        suspended=paused;
    }
    if (paused) return;
    for (int i=0;i<BLOCKS && music_active();++i) {
        WAVEHDR *h=&headers[next];
        if (h->dwFlags&WHDR_INQUEUE) break;
        for (int j=0;j<TICKS;++j)
            music_render(samples[next]+j*FM_FRAMES*2);
        if (waveOutWrite(device,h,sizeof *h)) break;
        next=(next+1)%BLOCKS;
    }
}
