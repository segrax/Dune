/* state.c with an entry point for simcall_probe.c. */
#include "../src/state.c"
#include "simcall.h"

int call_init_locations(const uint8_t *regions) { return init_locations(regions); }

/* 1B42D on, 1B4EA, 1B4BB and 1B473 on the save image of 0x567A bytes. */
size_t call_image_size(void) { return IMAGE; }
void call_assemble_image(uint8_t *image) { assemble_image((SaveImage *)image); }
void call_restore_image(const uint8_t *image) { restore_image((const SaveImage *)image); }
size_t call_pack_save_rle(uint8_t *out, const uint8_t *image) { return pack_save_rle(out, image); }
int call_unpack_save_rle(uint8_t *image, const uint8_t *data, size_t n)
{
    return unpack_save_rle(image, data, n);
}
