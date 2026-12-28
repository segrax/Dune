#include "archive.h"
#include "dos_image.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Resource loader, DNCDPRG 1E675..1F435. DUNE.DAT holds a word slot
   count then 25-byte records: name[16], size dword, offset dword and a
   spare byte. DOS turns the records into a compact index of 10-byte
   entries keyed by resource_key, searched through 64 five-byte buckets. */

#define RECORD 25
#define ENTRY 10
#define RETRIES 3

static uint8_t game_ds[0x10000 + 16];      /* DS 1F4B0 as loaded (dos_image.h) */
static uint8_t directory[0x10000 + RECORD]; /* scratch segment 39B9+800 */
static uint8_t archive_index[0x10000 + ENTRY]; /* arena far pointer DBBC */
static int ds_loaded;
static uint16_t archive_handle;   /* DBBA */
static uint16_t index_end;        /* D820 */
static uint16_t current_resource; /* CE78 */
static uint8_t defer_unpack;      /* CE71 */
static char music_extension[4] = "HSQ";

/* The path buffer at DS:3826 and its insertion point at DS:38A6. */
static char resource_path[512];
static size_t path_insert;

static uint16_t word(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static void put_word(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

/* INT 21h 3Dh, 42h, 3Fh and 3Eh. Handle 0 means carry set. */
static FILE *files[16];

static uint16_t dos_open(const char *path)
{
    for (uint16_t i = 5; i < 16; ++i)
        if (!files[i])
            return (files[i] = fopen(path, "rb")) ? i : 0;
    return 0;
}

static int dos_seek(uint16_t handle, uint32_t offset, int origin, uint32_t *position)
{
    long end;
    if (handle >= 16 || !files[handle] || fseek(files[handle], (long)offset, origin) ||
        (end = ftell(files[handle])) < 0)
        return 0;
    if (position)
        *position = (uint32_t)end;
    return 1;
}

static uint32_t dos_read(uint16_t handle, void *buffer, uint32_t count)
{
    return handle < 16 && files[handle] ? (uint32_t)fread(buffer, 1, count, files[handle]) : 0;
}

static void dos_close(uint16_t handle)
{
    if (handle < 16 && files[handle])
        fclose(files[handle]);
    if (handle < 16)
        files[handle] = NULL;
}

/* Native. The resource table at DS:31FF and its strings come from the
   load image, before state_init copies the rest of DS. */
static int load_game_ds(const char *path)
{
    const char *slash = strrchr(path, '/'), *back = strrchr(path, '\\');
    size_t length;
    if (back && (!slash || back > slash))
        slash = back;
    length = slash ? (size_t)(slash - path + 1) : 0;
    if (length + 13 > sizeof resource_path)
        return 0;
    memcpy(resource_path, path, length);
    path_insert = length;
    if (ds_loaded)
        return 1;
    dos_data_segment(game_ds, &world_image, &ui_image);
    return ds_loaded = 1;
}

static uint16_t try_open_resource(const char *name, uint32_t *length, uint32_t *position);
static uint32_t read_and_close_file(uint16_t handle, uint8_t *buffer, uint32_t capacity);
static int archive_read(uint8_t *buffer, uint32_t count);
static int resource_key(const uint8_t *si, const uint8_t *ds, uint16_t *key, uint8_t *bank);
static uint16_t find_archive_entry(uint16_t key, uint8_t bank, int *found);
static void read_archive_directory(void);
static void store_archive_entry(uint16_t di, uint16_t key, uint8_t bank, const uint8_t *record);
static char names[0x10000 / RECORD + 1][17];

/* 1E675. Each DNMAJn patch file runs before the archive opens. The digit
   at DS:37F7 stays advanced, as in DOS. */
int open_archive(const char *path)
{
    unsigned si;
    uint16_t di, dx;
    int count = 0;
    archive_close();
    if (!path || !load_game_ds(path))
        return 0;
    for (;;) {
        uint32_t length, position;
        uint16_t handle = try_open_resource((const char *)game_ds + 0x37f2, &length, &position);
        if (handle) {
            read_and_close_file(handle, archive_index, 0xffff);
            /* A patch starting with MOV AX,AX is far-called with DX=31FF.
               Its 16-bit code cannot run natively. */
        }
        if (++game_ds[0x37f7] > '9')
            break;
    }
    if (!(archive_handle = dos_open(path)))
        return 0;
    read_archive_directory();

    /* 1E6B0. Sentinel entry 145 sorts after every key. */
    memset(archive_index, 0, sizeof archive_index);
    put_word(archive_index, 0x145);
    memset(archive_index + 2, 0xff, 0x14d);
    index_end = 0x14f;
    si = 2;
    do {
        uint16_t key;
        uint8_t bank;
        int found;
        memcpy(names[count++], directory + si, 16);
        if (resource_key(directory + si, directory, &key, &bank)) {
            di = find_archive_entry(key, bank, &found);
            /* A repeated key overwrites in place but still grows the index. */
            if (!found)
                memmove(archive_index + di + ENTRY, archive_index + di, (uint16_t)(index_end - di));
            store_archive_entry(di, key, bank, directory + si);
            index_end = (uint16_t)(index_end + ENTRY);
        }
        si += RECORD;
    } while (si < 0x10000 && directory[si] && index_end <= 0x10000 - 2 * ENTRY);
    names[count][0] = 0;

    /* 1E70B. Bucket k starts at entry 145+k*dx and holds the next key. */
    dx = (uint16_t)((index_end - 0x145) / 0x280 * ENTRY);
    si = 0x145;
    di = 2;
    while (di < 0x140) {
        si = (uint16_t)(si + dx);
        memcpy(archive_index + di, archive_index + si, 3);
        put_word(archive_index + di + 3, (uint16_t)si);
        di = (uint16_t)(di + 5);
    }
    /* advance_arena by D820 bytes is platform. */
    return 1;
}

/* 1E741 */
static void read_archive_directory(void)
{
    for (int retry = 0; retry < RETRIES; ++retry) {
        memset(directory, 0, sizeof directory);
        if (dos_seek(archive_handle, 0, SEEK_SET, NULL) && archive_read(directory, 0xffff))
            return;
    }
}

/* 1E75B */
static void store_archive_entry(uint16_t di, uint16_t key, uint8_t bank, const uint8_t *record)
{
    uint8_t *entry = archive_index + di;
    put_word(entry, key);
    entry[2] = bank;
    memcpy(entry + 3, record + 16, 3);
    memcpy(entry + 6, record + 20, 4);
}

/* 1E826. Called by init_sound_drivers at 1E81D after the music driver
   renames its ten tracks. Only keys already present are replaced. */
void refresh_archive_entries(void)
{
    unsigned si = 2;
    if (!archive_handle)
        return;
    read_archive_directory();
    for (int cx = 0xfa; cx; --cx, si += RECORD) {
        uint16_t key;
        uint8_t bank;
        int found;
        if (!resource_key(directory + si, directory, &key, &bank))
            continue;
        uint16_t di = find_archive_entry(key, bank, &found);
        if (found)
            store_archive_entry(di, key, bank, directory + si);
    }
}

/* Native. The driver at [396D] is called with BP=3349 and CX=10 and
   patches the extensions of the music names, HSQ, AGD or M32. */
void archive_music_extension(const char *extension)
{
    if (!ds_loaded || !extension || strlen(extension) != 3 || !strcmp(music_extension, extension))
        return;
    memcpy(music_extension, extension, 4);
    for (int i = 0; i < 10; ++i) {
        char *name = (char *)game_ds + word(game_ds + 0x3349 + 2 * i);
        char *dot = memchr(name, '.', 13);
        if (dot)
            memcpy(dot + 1, extension, 3);
    }
    refresh_archive_entries();
}

static unsigned char *read_resource(const char *name, size_t *size);
static unsigned char *read_resource_file(const char *name, size_t *size);
static unsigned char *unpack_if_hsq(unsigned char *data, size_t *size);

/* 1F0A0. load_core_tables loads DIALOGUE through DS:4C60 and unpacks it
   into the caller's buffer. */
unsigned char *load_hsq_via_scratch(unsigned index, size_t *size)
{
    unsigned char *packed, *data;
    size_t packed_size;
    ++defer_unpack;
    packed = load_resource(index, &packed_size);
    --defer_unpack;
    data = packed ? hsq_unpack(packed, packed_size, size) : NULL;
    free(packed);
    if (!data && size)
        *size = 0;
    return data;
}

/* 1F0B9. Entries hold the arena size in paragraphs before the name.
   ensure_arena_space and advance_arena are platform. */
unsigned char *load_resource(unsigned index, size_t *size)
{
    size_t n = 0;
    unsigned char *data = NULL;
    if (ds_loaded && index < 247) {
        current_resource = (uint16_t)index;
        data = read_resource((const char *)game_ds + word(game_ds + 0x31ff + 2 * index) + 2, &n);
    }
    if (size)
        *size = data ? n : 0;
    return data;
}

/* 1F0D6. Resources below CE70 go through the block cache, which is
   platform. */
static unsigned char *read_resource(const char *name, size_t *size)
{
    unsigned char *data = read_resource_file(name, size);
    return data ? unpack_if_hsq(data, size) : NULL;
}

static unsigned char *read_unindexed_member(const char *name, size_t *size);

/* Native entry for callers that name a resource. */
unsigned char *archive_load(const char *name, size_t *size)
{
    size_t n = 0;
    unsigned char *data = name && ds_loaded ? read_resource(name, &n) : NULL;
    if (!data && name && archive_handle)
        data = read_unindexed_member(name, &n);
    if (size)
        *size = data ? n : 0;
    return data;
}

static uint16_t open_archive_member(const char *name, uint32_t *length, uint32_t *position);
static const char *build_resource_path(const char *name);
static uint16_t open_loose_file(const char *name, uint32_t *length, uint32_t *position);
static void file_not_found(const char *name);

/* 1F1FB. bp:cx is the length and dx:ax the position. */
static uint16_t try_open_resource(const char *name, uint32_t *length, uint32_t *position)
{
    uint16_t handle = open_archive_member(name, length, position);
    if (handle)
        return handle;
    return open_loose_file(name, length, position);
}

/* Port: inspect a fixed-size HNM directory prefix without reading
   the whole movie during 1CE6C. Return the full member length. */
size_t archive_prefix(const char *name,unsigned char *dst,size_t capacity)
{
    uint32_t size,position;
    uint16_t handle=try_open_resource(name,&size,&position);
    if (!handle) return 0;
    int ok=size>=capacity && dos_seek(handle,position,SEEK_SET,NULL) &&
           dos_read(handle,dst,(uint32_t)capacity)==capacity;
    if (handle!=archive_handle) dos_close(handle);
    return ok ? size : 0;
}

/* 1A90B uses one DOS handle for the whole recording, including loose
   replacements. DBC4 is the remaining byte count minus one. */
typedef struct {
    uint32_t position, remaining;
    uint16_t handle;
    uint8_t sequence;
} VoiceStream;

static void close_stream(VoiceStream *stream)
{
    uint16_t handle=stream->handle;                  /* 1A9A1 */
    stream->handle=0;
    if (handle && handle!=archive_handle) dos_close(handle);
}

/* 1A93F. Seek for every block because DBBA may also serve the graphics
   loader. The final transfer includes the last byte, even on an exact
   multiple of 2000h. */
static unsigned seek_and_read_stream(VoiceStream *stream,uint8_t *data,uint8_t *tag)
{
    if (!dos_seek(stream->handle,stream->position,SEEK_SET,NULL)) return 0;
    uint32_t count=0x2000, prior=stream->remaining;
    stream->remaining-=count;
    if (prior<count) count=prior+1;
    unsigned received=dos_read(stream->handle,data,count);
    if (received!=count) return 0;
    stream->position+=received;
    if (stream->sequence<0x3f) ++stream->sequence;
    *tag=stream->sequence;
    if (stream->remaining&0x80000000u) {
        *tag|=0x80;
        close_stream(stream);
    }
    return received;
}

/* 1A90B open_voice_stream. Port: retain the two DMA blocks in file
   order for cue lookup and the contiguous Windows PCM submission. */
unsigned char *archive_voice(const char *name,size_t *size)
{
    *size=0;
    if (!name || !ds_loaded) return NULL;
    VoiceStream stream={0};
    uint32_t length=0;
    stream.handle=try_open_resource(name,&length,&stream.position);
    if (!stream.handle) return NULL;
    stream.remaining=length-1;
    uint8_t *data=length && length<0x80000000u ? malloc(length) : NULL;
    if (!data) {
        close_stream(&stream);
        return NULL;
    }
    uint8_t tag=0;
    do {
        unsigned bytes=seek_and_read_stream(&stream,data+*size,&tag);
        if (!bytes) {
            close_stream(&stream);
            free(data);
            *size=0;
            return NULL;
        }
        *size+=bytes;
    } while (!(tag&0x80));
    return data;
}

/* 1CDBF. Materialize the seekable movie image used by the HNM
   directory, audio queue and decoder. Retry short reads at their
   original position. Keep the physical origin for 1CB27 alignment. */
unsigned char *archive_movie(const char *name,size_t *size,size_t *base)
{
    *size=*base=0;
    if (!name || !ds_loaded) return NULL;
    uint32_t length=0,position=0;
    uint16_t handle=try_open_resource(name,&length,&position);
    if (!handle) return archive_load(name,size);
    unsigned char *data=length ? malloc(length) : NULL;
    uint32_t used=0;
    while (data && used<length) {
        uint32_t count=length-used;
        if (count>0xffff) count=0xffff;
        int retry;
        for (retry=0;retry<RETRIES;++retry)
            if (dos_seek(handle,position+used,SEEK_SET,NULL) &&
                dos_read(handle,data+used,count)==count) break;
        if (retry==RETRIES) {
            free(data);
            data=NULL;
            break;
        }
        used+=count;
    }
    if (handle!=archive_handle) dos_close(handle);
    if (data) {
        *base=position;
        *size=length;
    }
    return data;
}

/* 1F204 */
static uint16_t open_loose_file(const char *name, uint32_t *length, uint32_t *position)
{
    uint16_t handle = dos_open(build_resource_path(name));
    if (!handle)
        return 0;
    dos_seek(handle, 0, SEEK_END, length);
    dos_seek(handle, 0, SEEK_SET, position);
    return handle;
}

/* 1F229. DOS copies the name into "File not found:" at DS:36C4 and exits
   through 1003A. Native callers get a failure instead. */
static uint16_t open_required_resource(const char *name, uint32_t *length, uint32_t *position)
{
    uint16_t handle = try_open_resource(name, length, position);
    if (!handle)
        file_not_found(name);
    return handle;
}

/* 1F22F. Twelve bytes of the name, so a shorter name ends the text
   with its own terminator. */
static void file_not_found(const char *name)
{
    size_t n = strlen(name);
    memcpy(game_ds + 0x36c4, name, n < 12 ? n + 1 : 12);
    put_word(game_ds + 0x3cbc, 0x36b4);
}

/* 1F244. DOS reads the low word of the length and retries short reads.
   Native reads the whole member, since resident movies exceed 64K. */
static unsigned char *read_resource_file(const char *name, size_t *size)
{
    for (int retry = 0; retry < RETRIES; ++retry) {
        uint32_t length = 0, position;
        uint16_t handle = open_required_resource(name, &length, &position);
        unsigned char *data;
        if (!handle)
            return NULL;
        if (!(data = malloc(length ? length : 1)))
            return NULL;
        if (handle != archive_handle) {
            *size = read_and_close_file(handle, data, length);
            return data;
        }
        if (archive_read(data, length)) {
            *size = length;
            return data;
        }
        free(data);
    }
    return NULL;
}

/* 1F255. load_save_slot reads a loose file without the archive. */
unsigned char *read_loose_file(const char *name, size_t *size)
{
    uint32_t length = 0, position;
    uint16_t handle = open_loose_file(name, &length, &position);
    unsigned char *data;
    if (size)
        *size = 0;
    if (!handle) {
        file_not_found(name);
        return NULL;
    }
    if (length > 0xffff)
        length = 0xffff;
    if (!(data = malloc(length ? length : 1))) {
        dos_close(handle);
        return NULL;
    }
    length = read_and_close_file(handle, data, length);
    if (size)
        *size = length;
    return data;
}

/* 1F260. DOS always asks for FFFFh bytes. */
static uint32_t read_and_close_file(uint16_t handle, uint8_t *buffer, uint32_t capacity)
{
    uint32_t count = dos_read(handle, buffer, capacity);
    dos_close(handle);
    return count;
}

static void archive_seek(uint32_t position);

/* 1F2A7. Entries store a 24-bit size and a 32-bit offset. */
static uint16_t open_archive_member(const char *name, uint32_t *length, uint32_t *position)
{
    uint16_t key, di;
    uint8_t bank;
    int found;
    if (archive_handle < 1 || !resource_key((const uint8_t *)name, NULL, &key, &bank))
        return 0;
    di = find_archive_entry(key, bank, &found);
    if (!found)
        return 0;
    *length = archive_index[di + 5] << 16 | word(archive_index + di + 3);
    *position = word(archive_index + di + 6) | (uint32_t)word(archive_index + di + 8) << 16;
    archive_seek(*position);
    return archive_handle;
}

/* 1F2D6 */
static void archive_seek(uint32_t position)
{
    dos_seek(archive_handle, position, SEEK_SET, NULL);
}

/* 1F2EA. Carry is set on a short read. */
static int archive_read(uint8_t *buffer, uint32_t count)
{
    return dos_read(archive_handle, buffer, count) == count;
}

/* 1F2FC */
static const char *build_resource_path(const char *name)
{
    size_t n = strlen(name);
    if (path_insert + n >= sizeof resource_path)
        n = sizeof resource_path - path_insert - 1;
    memcpy(resource_path + path_insert, name, n);
    resource_path[path_insert + n] = 0;
    return resource_path;
}

/* 1F314. Names compare as a prefix of up to 16 bytes, and the current
   resource is tried before the table scan. Voice names like PA\PA190I.VOC
   encode their key. open_archive and refresh_archive_entries call this
   with DS on the directory, so CE78 and the fast-path table pointer are
   read from the directory buffer; ds is NULL for the game DS. */
static int resource_key(const uint8_t *si, const uint8_t *ds, uint16_t *key, uint8_t *bank)
{
    uint16_t ax, bx, cx, di;
    uint8_t dl, al;
    for (cx = 0; cx < 16 && si[cx]; ++cx)
        ;
    if (cx >= 9 && si[2] == '\\' && si[3] == 'P')
        goto voice;
    ax = ds ? word(ds + 0xce78) : current_resource;
    di = (uint16_t)(word((ds ? ds : game_ds) + (uint16_t)(2 * ax + 0x31ff)) + 2);
    if (cx && !memcmp(si, game_ds + di, cx))
        goto found;
    for (ax = 0; ax < 0xf7; ++ax)
        if (cx && !memcmp(si, game_ds + word(game_ds + 0x31ff + 2 * ax) + 2, cx))
            goto found;
    return 0;
found:
    *key = ax;
    *bank = 0;
    return 1;

voice:
    si += 4;
    dl = (uint8_t)(*si++ - 0x40);
    bx = 0;
    for (cx = 3; cx; --cx) {
        al = *si++;
        if (al >= 'A')
            al = (uint8_t)(al - 7);
        bx = (uint16_t)(bx << 4 | (al & 15));
    }
    dl = (uint8_t)(dl << 1 | (*si++ >= 'O'));
    al = *si;
    if (al >= 'A')
        bx |= (uint16_t)((uint8_t)((al - 'A') << 4) << 8);
    *key = bx;
    *bank = dl;
    return 1;
}

static int key_above(uint16_t key, uint8_t bank, const uint8_t *p)
{
    return bank != p[2] ? bank > p[2] : key > word(p);
}

/* 1F3A7. Scan the buckets, then the entries, while the key is above.
   ZF is an exact match. */
static uint16_t find_archive_entry(uint16_t key, uint8_t bank, int *found)
{
    uint16_t di = 0;
    while (key_above(key, bank, archive_index + di + 2))
        di = (uint16_t)(di + 5);
    di = word(archive_index + di);
    while (key_above(key, bank, archive_index + di))
        di = (uint16_t)(di + ENTRY);
    *found = archive_index[di + 2] == bank && word(archive_index + di) == key;
    return di;
}

typedef struct {
    const unsigned char *src, *end;
    unsigned bits;
} HsqStream;

/* Flag words and payload share the same source pointer. Bit 16 marks
   the end of each flag word as we shift out the low bits. */
static int next_bit(HsqStream *s)
{
    int bit;
    if (s->bits == 1) {
        if (s->end - s->src < 2)
            return -1;
        s->bits = 0x10000u | word(s->src);
        s->src += 2;
    }
    bit = s->bits & 1;
    s->bits >>= 1;
    return bit;
}

static int hsq_header(const unsigned char *p, size_t size)
{
    return size >= 6 && !p[2] && word(p + 3) >= 6 && word(p + 3) <= size &&
           ((p[0] + p[1] + p[2] + p[3] + p[4] + p[5]) & 255) == 0xab;
}

/* 1F3D3. CE71 defers unpacking. The six header bytes sum to ABh and
   byte 2 is zero. DOS unpacks in place; native returns a new buffer and
   keeps the raw data if it does not decode. */
static unsigned char *unpack_if_hsq(unsigned char *data, size_t *size)
{
    unsigned char *decoded;
    size_t decoded_size;
    if (defer_unpack || !hsq_header(data, *size))
        return data;
    if (!(decoded = hsq_unpack(data, *size, &decoded_size)))
        return data;
    free(data);
    *size = decoded_size;
    return decoded;
}

/* 1F403 and 1F435 */
unsigned char *hsq_unpack(const unsigned char *data, size_t size, size_t *out_size)
{
    HsqStream s;
    unsigned char *out;
    size_t capacity, pos = 0;

    if (out_size)
        *out_size = 0;
    if (!data || !hsq_header(data, size))
        return NULL;
    capacity = word(data);
    out = malloc(capacity);
    if (!out)
        return NULL;
    s.src = data + 6;
    s.end = data + word(data + 3);
    s.bits = 1;
    for (;;) {
        size_t distance, length;
        int flag = next_bit(&s);
        if (flag < 0)
            goto fail;
        if (flag) {
            if (s.src == s.end || pos == capacity)
                goto fail;
            out[pos++] = *s.src++;
            continue;
        }
        flag = next_bit(&s);
        if (flag < 0)
            goto fail;
        if (flag) {
            unsigned code;
            if (s.end - s.src < 2)
                goto fail;
            code = word(s.src);
            s.src += 2;
            distance = 8192 - (code >> 3);
            length = code & 7;
            if (!length) {
                if (s.src == s.end)
                    goto fail;
                length = *s.src++;
                if (!length)
                    break;
            }
        } else {
            int high = next_bit(&s);
            int low = next_bit(&s);
            if (high < 0 || low < 0 || s.src == s.end)
                goto fail;
            length = 2 * high + low;
            distance = 256 - *s.src++;
        }
        length += 2;
        if (distance > pos || length > capacity - pos)
            goto fail;
        /* Forward copies allow a run to repeat its own leading bytes. */
        while (length--) {
            out[pos] = out[pos - distance];
            ++pos;
        }
    }
    if (pos != capacity)
        goto fail;
    if (out_size)
        *out_size = pos;
    return out;
fail:
    free(out);
    return NULL;
}

/* Native. AABBBBB, SEQB and SEQQ are on the CD but not in the resource
   table, so DOS cannot reach them. Tools may still read them by name. */
static unsigned char *read_unindexed_member(const char *name, size_t *size)
{
    for (int i = 0; names[i][0]; ++i) {
        const uint8_t *record = directory + 2 + RECORD * i;
        uint32_t length = record[16] | record[17] << 8 | (uint32_t)record[18] << 16;
        unsigned char *data;
        if (strcmp(names[i], name))
            continue;
        archive_seek(word(record + 20) | (uint32_t)word(record + 22) << 16);
        if (!(data = malloc(length ? length : 1)))
            return NULL;
        if (!archive_read(data, length)) {
            free(data);
            return NULL;
        }
        *size = length;
        return unpack_if_hsq(data, size);
    }
    return NULL;
}

/* Native. */
int archive_open(const char *path)
{
    return open_archive(path);
}

void archive_close(void)
{
    if (archive_handle)
        dos_close(archive_handle);
    archive_handle = 0;
    index_end = 0;
    names[0][0] = 0;
}

/* Native test helpers over the directory records. */
int archive_count(void)
{
    int n = 0;
    while (names[n][0])
        ++n;
    return n;
}

const char *archive_name(int index)
{
    return index >= 0 && index < archive_count() ? names[index] : NULL;
}

/* Native views for tools/archive_probe.c. */
const unsigned char *archive_index_bytes(unsigned *end)
{
    *end = index_end;
    return archive_index;
}

int archive_key(const char *name, unsigned resource, unsigned *key, unsigned *bank, unsigned *entry,
                int *found)
{
    uint16_t k;
    uint8_t b;
    current_resource = (uint16_t)resource;
    if (!ds_loaded || !resource_key((const uint8_t *)name, NULL, &k, &b))
        return 0;
    *key = k;
    *bank = b;
    *entry = find_archive_entry(k, b, found);
    return 1;
}
