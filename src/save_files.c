#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "save_files.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

int save_directory_exists(const char *path)
{
#ifdef _WIN32
    DWORD flags = GetFileAttributesA(path);
    return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_DIRECTORY) &&
           !(flags & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    struct stat st;
    return lstat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

int save_directory_open(const char *data_path, char directory[SAVE_PATH_SIZE])
{
    char path[SAVE_PATH_SIZE];
    directory[0] = 0;
    if (!data_path || !*data_path)
        return 0;
#ifdef _WIN32
    DWORD n = GetFullPathNameA(data_path, sizeof path, path, NULL);
    if (!n || n >= sizeof path)
        return 0;
#else
    if (data_path[0] == '/') {
        if (strlen(data_path) >= sizeof path)
            return 0;
        strcpy(path, data_path);
    } else {
        if (!getcwd(path, sizeof path) || strlen(path)+2+strlen(data_path) > sizeof path)
            return 0;
        strcat(path, "/");
        strcat(path, data_path);
    }
#endif
    for (char *p = path; *p; ++p)
        if (*p == '\\')
            *p = '/';
    static const char suffix[] = "/data/dune.dat";
    size_t length = strlen(path);
    if (length < sizeof suffix)
        return 0;
    char *end = path + length - (sizeof suffix - 1);
    for (size_t i = 0; i < sizeof suffix - 1; ++i)
        if (tolower((unsigned char)end[i]) != suffix[i])
            return 0;
    if ((size_t)(end-path) + sizeof "/saves/dune37s0.sav.tmp" > sizeof path)
        return 0;
    strcpy(end, "/saves");
#ifdef _WIN32
    if (!CreateDirectoryA(path, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return 0;
#else
    if (mkdir(path, 0700) && errno != EEXIST)
        return 0;
#endif
    if (!save_directory_exists(path))
        return 0;
    strcpy(directory, path);
    return 1;
}

/* Write to a sibling file so the rename stays on the same volume. */
int save_file_replace(const char *path, const void *data, size_t n)
{
    /* Keep the previous slot intact on a short write or failed close. */
    char *tmp = malloc(strlen(path) + sizeof ".tmp");
    if (!tmp) return 0;
    strcpy(tmp, path);
    strcat(tmp, ".tmp");
    FILE *file = fopen(tmp, "wbx");
    int ok = 0;
    if (file) {
        ok = fwrite(data, 1, n, file) == n;
        if (fclose(file)) ok = 0;
#ifdef _WIN32
        if (ok) ok = MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
        if (ok) ok = rename(tmp, path) == 0;
#endif
        if (!ok) remove(tmp);
    }
    free(tmp);
    return ok;
}
