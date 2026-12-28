#include "slots.h"
#include "state.h"
#include "save_files.h"
#include "text.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static char directory[SAVE_PATH_SIZE];

void slots_close(void)
{
    directory[0] = 0;
}

/* 1E54D WRI. Port: only use an existing save directory. */
int slots_open_directory(const char *path)
{
    slots_close();
    if (!path || !*path || strlen(path)>=sizeof directory) return 0;
    size_t n=strlen(path);
    if (n>1 && path[n-1]=='\\' && path[n-2]!=':') --n;
    memcpy(directory,path,n);
    directory[n]=0;
    if (save_directory_exists(directory)) return 1;
    slots_close();
    return 0;
}

int slots_open(const char *data_path)
{
    return save_directory_open(data_path, directory);
}

int slots_available(void)
{
    return directory[0] != 0;
}

/* 1B389. DOS receives a zero-based row and adds ASCII '1'. The initial
   snapshot uses row FFh. Native IDs are the resulting filename digits. */
static int slot_path(char *path, unsigned id)
{
    if (!directory[0] || id >= SLOT_COUNT || !save_directory_exists(directory))
        return 0;
    sprintf(path, "%s/dune37s%u.sav", directory, id);
    return 1;
}

int slot_save(unsigned id)
{
    char path[SAVE_PATH_SIZE];
    return slot_path(path, id) && state_save(path);
}

int slot_load(unsigned id)
{
    char path[SAVE_PATH_SIZE];
    return slot_path(path, id) && state_load(path);
}

/* 1B30F. Menu availability depends only on the two-byte time header. */
int slot_status(unsigned id, uint16_t *ticks)
{
    char path[SAVE_PATH_SIZE];
    uint16_t ignored;
    return slot_path(path, id) && state_time(path, ticks ? ticks : &ignored);
}

/* 1B2CD insert_slot_date_and_time: D816 (ticks) into the day and time
   fields of a log label. The second number ends the day field. Command
   279 holds sixteen localized time strings of ten bytes each. */
void insert_slot_date_and_time(char *text, uint16_t ticks)
{
    char *p = text;
    for (int i = 0; i < 2; ++i) {
        while (*p && !isdigit((unsigned char)*p))
            ++p;
        while (isdigit((unsigned char)*p))
            ++p;
    }
    /* 1B2CD uses fixed-width records, including leading blanks. */
    const uint8_t *end, *times=get_text_pointer(279,&end);
    char digits[4];
    if (p-text < 3 || strlen(p) < 13 ||
        !times || end-times < 160)
        return;
    unsigned day = ((uint16_t)(ticks+3) >> 4) + 1u;
    sprintf(digits, "%3u", day > 999 ? 999 : day);
    memcpy(p-3, digits, 3);
    memcpy(p+3, times + 10*(ticks & 15), 10);
}

/* 1B2C4 label_save_slot: only the logs (38AFh up to '2') are dated, from
   the slot's two-byte time header. */
int slot_label(unsigned id, char *text, size_t capacity)
{
    uint16_t ticks;
    int present = slot_status(id, &ticks);
    if (!text || !capacity)
        return present;
    *text = 0;
    if (id >= SLOT_COUNT)
        return 0;
    if (!text_read(0, id ? 270+id : 186, 0, text, capacity) ||
        !present || id < SLOT_LOG1 || id > SLOT_LOG2)
        return present;
    insert_slot_date_and_time(text, ticks);
    return present;
}
