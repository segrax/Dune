/* Emit the compact DUNE.DAT index and key lookups for check_archive.py.
   stdin holds "resource name" lines. Output: the index built by 1E675,
   one record per lookup through 1F314 and 1F3A7, then the index after
   1E826 refreshes the music tracks as M32 and again as HSQ. */
#include "archive.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void put_word(unsigned value)
{
    putchar(value & 255);
    putchar(value >> 8 & 255);
}

static void put_index(void)
{
    unsigned end;
    const unsigned char *index = archive_index_bytes(&end);
    put_word(end);
    fwrite(index, 1, end, stdout);
}

int main(void)
{
    char line[64];
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1)
        return 1;
#endif
    if (!archive_open("data/DUNE.DAT"))
        return 2;
    put_index();
    while (fgets(line, sizeof line, stdin)) {
        unsigned resource, key = 0, bank = 0, entry = 0;
        int found = 0, length = 0, ok;
        char *name;
        line[strcspn(line, "\r\n")] = 0;
        if (sscanf(line, "%u %n", &resource, &length) != 1)
            return 3;
        name = line + length;
        ok = archive_key(name, resource, &key, &bank, &entry, &found);
        putchar(ok);
        put_word(key);
        putchar(bank);
        put_word(entry);
        putchar(found);
    }
    archive_music_extension("M32");
    put_index();
    archive_music_extension("HSQ");
    put_index();
    archive_close();
    return ferror(stdout) != 0;
}
