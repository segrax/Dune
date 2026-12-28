#ifndef DUNE_ARCHIVE_H
#define DUNE_ARCHIVE_H

#include <stddef.h>

/* The DS load image (dos_image.h) supplies the resource table. Loose
   resource and DNMAJn patch files are looked for beside DUNE.DAT. */
int archive_open(const char *path);
int open_archive(const char *path);
void archive_close(void);

/* Test helpers. The directory owns the names until the next open. */
size_t archive_prefix(const char *name,unsigned char *dst,size_t capacity);
int archive_count(void);
const char *archive_name(int index);

/* Caller frees returned data. On error return NULL and set size to zero. */
unsigned char *archive_movie(const char *name, size_t *size, size_t *base);
unsigned char *archive_voice(const char *name, size_t *size);
unsigned char *archive_load(const char *name, size_t *size);
unsigned char *load_resource(unsigned index, size_t *size);
unsigned char *load_hsq_via_scratch(unsigned index, size_t *size);
unsigned char *read_loose_file(const char *name, size_t *size);
unsigned char *hsq_unpack(const unsigned char *data, size_t size, size_t *out_size);

/* The music driver renames its ten tracks to HSQ, AGD or M32. */
void archive_music_extension(const char *extension);
void refresh_archive_entries(void);

/* Views for tools/archive_probe.c. */
const unsigned char *archive_index_bytes(unsigned *end);
int archive_key(const char *name, unsigned resource, unsigned *key, unsigned *bank, unsigned *entry,
                int *found);

#endif
