#include "dos_image.h"
#include "state.h"

#include <stdio.h>
#include <string.h>

/* The tables tools/gen_tables.py wrote must match DNCDPRG.EXE (CD 3.7)
   byte for byte. Without the EXE there is nothing to compare: skip. */
#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

enum { CS = 0x200, DS = 0xf4b * 16 + CS };

static unsigned char exe[0x20000];

static int same(const void *table, long offset, size_t size, const char *name)
{
    if (!memcmp(table, exe + offset, size)) return 1;
    for (size_t i = 0; i < size; ++i)
        if (((const unsigned char *)table)[i] != exe[offset + i]) {
            fprintf(stderr, "%s differs at +%04zX: %02X, EXE %02X\n", name, i,
                    ((const unsigned char *)table)[i], exe[offset + i]);
            break;
        }
    return 0;
}

int main(void)
{
    FILE *file = fopen("data/DNCDPRG.EXE", "rb");
    if (!file) return 77;
    size_t n = fread(exe, 1, sizeof exe, file);
    fclose(file);
    CHECK(n >= DS + 0x3cbc);
    CHECK(same(&world_image, DS, sizeof world_image, "World"));
    /* dos_image.c lays the tables and ui_image out as DOS does. */
    static uint8_t image[0x3cbc];
    dos_data_segment(image, &world_image, &ui_image);
    CHECK(same(image, DS, sizeof image, "DS"));
    CHECK(same(story_history_image, CS + 0xaa, sizeof story_history_image, "history"));
    CHECK(same(&intro_script_image, CS + 0x337, sizeof intro_script_image, "IntroScript"));
    CHECK(same(story_scenes, CS + SCENES_START, sizeof story_scenes, "scenes"));
    CHECK(same(credit_slides, CS + 0x165a, sizeof credit_slides, "credits"));
    return 0;
}
