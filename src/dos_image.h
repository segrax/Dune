#ifndef DUNE_DOS_IMAGE_H
#define DUNE_DOS_IMAGE_H

#include <stdint.h>

#include "intro.h"
#include "world.h"

/* What DNCDPRG.EXE (CD 3.7) holds before 1E594 runs, written out by
   tools/gen_tables.py: the save variables (world_image) and the interface
   state (ui_image) in startup.c, the CS tables in code_tables.c.
   state_init copies them, as DOS starts from its load image. */
extern const World world_image;               /* DS:0000 */
extern const Interface ui_image;              /* DS:14C8.. */
extern const uint8_t story_history_image[0xa2]; /* CS:00AA */
extern const IntroScript intro_script_image;  /* CS:0337 */

/* dos_image.c: DS:0000..3CBB as DOS lays it out, from VARIABLES, the
   tables and INTERFACE. archive.c reads the startup image by offset. */
void dos_data_segment(uint8_t ds[0x3cbc], const World *variables, const Interface *interface);

#endif
