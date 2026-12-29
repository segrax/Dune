#include "archive.h"
#include "console.h"
#include "init.h"
#include "sprite.h"
#include "state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t screen[64000];
static unsigned colours[256];
static int trace;

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "console:%d %s\n", __LINE__, #expr); return 1; } } while (0)

static int resource(const char *name)
{
    size_t size;
    uint8_t *data = archive_load(name, &size);
    uint16_t length = (uint16_t)size;
    int ok = data && length == size && fwrite(&length, 2, 1, stdout) == 1 &&
             fwrite(data, 1, size, stdout) == size;
    free(data);
    return ok;
}

static int sample(void)
{
    if (!trace) return 1;
    uint16_t seed = random_masked_state();
    uint8_t dac[768];
    for (int i = 0; i < 256; ++i) {
        dac[3*i] = (uint8_t)(colours[i] >> 18);
        dac[3*i+1] = (colours[i] >> 10) & 63;
        dac[3*i+2] = (colours[i] >> 2) & 63;
    }
    return fwrite(screen, sizeof screen, 1, stdout) == 1 &&
           fwrite(dac, sizeof dac, 1, stdout) == 1 &&
           fwrite(&seed, 2, 1, stdout) == 1 &&
           fwrite(session.anchors + 9, sizeof(ActorAnchor), 3, stdout) == 3;
}

int main(int argc, char **argv)
{
    trace = argc == 2 && !strcmp(argv[1], "--dos");
    CHECK(archive_open("data/DUNE.DAT") && game_init(42) && state_init());
    if (trace) {
#ifdef _WIN32
        CHECK(_setmode(_fileno(stdout), _O_BINARY) != -1);
#endif
        CHECK(resource("DNVGA.HSQ") && resource("COMM.HSQ"));
    }
    CHECK(vga_initial_palette(colours));
    for (int i = 0; i < 64000; ++i) screen[i] = (uint8_t)(i*13 + i/320);
    CHECK(console_draw(screen, colours) && sample());
    CHECK(console_indicator(screen, colours, 2) && sample());
    for (unsigned i = 0; i < CONSOLE_SIGNAL_FRAMES; ++i) {
        CHECK(console_signal(screen, colours, i) && sample());
        CHECK(ui.console_panels[1].sprite == 19 + (i & 3));
        CHECK(ui.console_panels[2].sprite == (0x4000 | (19 + (i & 3))));
    }
    CHECK(console_indicator(screen, colours, 1) && sample());
    for (unsigned actor = 9; actor <= 11; ++actor) {
        for (unsigned i = 0; i < CONSOLE_CONNECT_FRAMES; ++i)
            CHECK(console_connect(screen, colours, i) && sample());
        CHECK(console_sender(screen, colours, actor) && sample());
        CHECK(session.anchors[actor].x == console_senders[actor-9].x);
        CHECK(session.anchors[actor].y == console_senders[actor-9].y);
        for (unsigned i = 0; i < CONSOLE_DISCONNECT_FRAMES; ++i)
            CHECK(console_disconnect(screen, colours, i) && sample());
        CHECK(console_draw(screen, colours) && sample());
    }
    CHECK(!console_sender(screen, colours, 12));
    CHECK(!console_connect(screen, colours, CONSOLE_CONNECT_FRAMES));
    CHECK(!console_disconnect(screen, colours, CONSOLE_DISCONNECT_FRAMES));
    game_shutdown();
    archive_close();
    return 0;
}
