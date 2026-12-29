/* Emit native resource loading results for check_resource.py.

   The probe includes archive.c for its static helpers. Each argument is
   a command letter, a colon and a resource name or index:
     T  try_open_resource and open_archive_member
     P  build_resource_path
     L  load_resource          S  load_hsq_via_scratch
     R  read_loose_file        V  archive_voice block by block
   Failures record the "File not found:" text at DS:36C4 and 3CBC. */
#include "../src/archive.c"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void emit_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static void emit_long(uint32_t value)
{
    emit_word(value&0xffff);
    emit_word(value>>16);
}

static void put_data(const unsigned char *data,size_t size)
{
    emit_long(data ? (uint32_t)size : 0xffffffffu);
    if (data) fwrite(data,1,size,stdout);
}

/* The message text up to its terminator, and the 3CBC pointer. */
static void put_failure(void)
{
    const uint8_t *text=game_ds+0x36b4;
    size_t n=0;
    while (n<0x30 && text[n]) ++n;
    putchar((int)n);
    fwrite(text,1,n,stdout);
    emit_word(word(game_ds+0x3cbc));
    memcpy(game_ds+0x36c4,"            ",12);
    put_word(game_ds+0x3cbc,0);
}

int main(int argc,char **argv)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!open_archive("data/DUNE.DAT")) return 1;
    for (int a=1;a<argc;++a) {
        const char *name=argv[a]+2;
        unsigned index=(unsigned)atoi(name);
        size_t size=0;
        unsigned char *data;
        switch (argv[a][0]) {
        case 'T': {
            uint32_t length=0,position=0;
            uint16_t handle=try_open_resource(name,&length,&position);
            putchar(!handle ? 0 : handle==archive_handle ? 1 : 2);
            emit_long(length);
            emit_long(position);
            if (handle && handle!=archive_handle) dos_close(handle);
            length=position=0;
            handle=open_archive_member(name,&length,&position);
            putchar(handle!=0);
            emit_long(length);
            emit_long(position);
            break;
        }
        case 'P': {
            const char *path=build_resource_path(name)+path_insert;
            putchar((int)strlen(path));
            fwrite(path,1,strlen(path),stdout);
            break;
        }
        case 'L':
            data=load_resource(index,&size);
            put_data(data,size);
            emit_word(current_resource);
            free(data);
            break;
        case 'S':
            data=load_hsq_via_scratch(index,&size);
            put_data(data,size);
            emit_word(current_resource);
            free(data);
            break;
        case 'R':
            data=read_loose_file(name,&size);
            put_data(data,size);
            free(data);
            break;
        case 'V': {
            static uint8_t block[0x2000];
            VoiceStream stream={0};
            uint32_t length=0;
            uint8_t tag=0;
            stream.handle=try_open_resource(name,&length,&stream.position);
            putchar(stream.handle!=0);
            if (!stream.handle) break;
            stream.remaining=length-1;
            do {
                unsigned bytes=seek_and_read_stream(&stream,block,&tag);
                emit_word(bytes);
                putchar(tag);
                fwrite(block,1,bytes,stdout);
                if (!bytes) break;
            } while (!(tag&0x80));
            putchar(stream.handle!=0);
            close_stream(&stream);
            break;
        }
        default:
            return 2;
        }
        if (argv[a][0]!='T' && argv[a][0]!='P' && argv[a][0]!='V') put_failure();
    }
    archive_close();
    return ferror(stdout)!=0;
}
