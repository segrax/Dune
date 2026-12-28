#ifndef DUNE_SAVE_FILES_H
#define DUNE_SAVE_FILES_H

#include <stddef.h>

enum { SAVE_PATH_SIZE = 260 };

/* Locate the folder holding DUNE.DAT, where the saves go. Recheck it before each slot access. */
int save_directory_open(const char *data_path, char directory[SAVE_PATH_SIZE]);
int save_directory_exists(const char *path);
int save_file_replace(const char *path, const void *data, size_t n);

#endif
