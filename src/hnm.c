#include "hnm.h"
#include "archive.h"
#include "mixer.h"
#include "sprite.h"
#include "world.h"
#include "state.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static unsigned word(const unsigned char *p)
{
    return p[0] | (p[1] << 8);
}

/* The VGA driver returns the size of one page at 1E5F8. The archive
   member is the file that DC04 reads sequentially. Film directories and
   the sound driver also access it independently of this decoder. */
enum { INPUT_SIZE=320*200, FILMS=37, MNT1=2, PALACE_VIEW=7 };
typedef struct {
    const unsigned char *header,*pixels;
    const unsigned char *sound; /* DC1C: the frame's SD chunk, or none (FFFFh) */
    unsigned char *decoded;
    unsigned char *next_data;   /* Port: the film the block belongs to */
    size_t prefix,length,next_offset,next_size;
    unsigned width,height,flags,next_descriptor,block,next_read;
    int transparent,status;
} PendingFrame;

/* Port: where the consumer continues once 1CC4E passes DBEC. */
typedef struct {
    unsigned char *data;
    size_t size, offset;
    unsigned descriptor;
} FilmSwitch;

typedef struct MovieInput {
    PendingFrame draw;      /* DC14:DC16 and DC1C:DC1E */
    unsigned interrupt;    /* DBB5 */
    unsigned char *source; /* the DC00 file */
    size_t source_size;
    unsigned source_id;
    unsigned char *loaded[3]; /* Port: archive copies owned by this stream */
    unsigned *palette;     /* 1C93C reloads the DAC on an uncached switch */
    FilmSwitch next;
    size_t base, position, remaining, cursor, loop_position, loop_length;
    unsigned read, write, limit, buffered, pending;
    unsigned ahead, loop_after, change_after, flags, ticks, status, invalid;
    uint16_t clock;        /* DC22 */
    unsigned char bytes[INPUT_SIZE];
} MovieInput;

/* 1CEB0. The eight bytes preceding each descriptor are DBF6 and
   DBFA. Port: positions are relative to the archive member. */
typedef struct { uint32_t offset,length; } FilmRange;
_Static_assert(sizeof(FilmRange)==8 && offsetof(FilmRange,length)==4,"1CEBF range");
static FilmRange film_ranges[FILMS];

/* 1CE53. The resident copies of the terrain films that the 'mm'
   blocks reference. Port: the whole member instead of the LOP file,
   whose four frames equal those after the HNM header. */
static struct { unsigned char *data; size_t size, base; } resident[FILMS];

static void open_and_cache_hnm_range(unsigned id)
{
    unsigned char header[24];
    unsigned flags=movie_flags(id);
    if (!(flags&8)) return;
    size_t size=archive_prefix(movie_name(id),header,sizeof header);
    if (!size) return;
    unsigned start=word(header);
    unsigned index=4+((flags&4) ? 16 : 0);          /* 1C9B4 */
    if (start<index+4 || start>size) return;
    uint32_t delta=word(header+index)|((uint32_t)word(header+index+2)<<16);
    if (delta>size-start) return;
    film_ranges[id]=(FilmRange){start+delta,(uint32_t)(size-start-delta)};
}

/* 1CE6C. Descriptor masks come from state.c before 1CEA3 opens
   MNT1 through PALACE. A missing range leaves the film uncached. */
void init_hnm_descriptors(void)
{
    memset(film_ranges,0,sizeof film_ranges);
    for (unsigned i=MNT1;i<=PALACE_VIEW;++i) open_and_cache_hnm_range(i);
}

/* 1CE53. Test the MNT1 descriptor at 3403 before selecting resources
   63h..68h. Port: keep the data until movie_release_resident. */
void movie_preload_resident(void)
{
    if (!(movie_flags(MNT1)&4)) return;
    for (unsigned id=MNT1;id<=PALACE_VIEW;++id)
        if (!resident[id].data)
            resident[id].data=archive_movie(movie_name(id),&resident[id].size,&resident[id].base);
}

void movie_release_resident(void)
{
    for (unsigned id=0;id<FILMS;++id) free(resident[id].data);
    memset(resident,0,sizeof resident);
}

/* 1CE07. DBEA counts queued blocks, DBEC wraps the displayed count
   and DBEE ends the current stream at a scheduled transition. */
static void reset_hnm_read_ahead(MovieInput *in)
{
    in->ahead=0;
    in->loop_after=in->change_after=0xffff;
}

/* 1CE4B. DC02 is the film that 1CB61 queues after block DBEE. */
void movie_schedule_transition(Movie *m,unsigned frame,unsigned next)
{
    runtime.films.next=(uint16_t)next;
    if (m && m->input) m->input->change_after=frame;
}

unsigned movie_queued(const Movie *m)
{
    return m->input ? m->input->ahead : 0;
}

/* 1CE1A. Only the ring; neither the file nor the frame counts move. */
static void reset_hnm_input(MovieInput *in)
{
    in->read=in->write=in->buffered=in->pending=0;
    in->limit=INPUT_SIZE;
}

/* 1CDBF. A successful resident read cannot be short. */
static int read_hnm_bytes(MovieInput *in,unsigned count)
{
    if (count>in->remaining || count>INPUT_SIZE-in->write) return 0;
    memcpy(in->bytes+in->write,in->source+in->position,count);
    in->write+=count;
    in->buffered+=count;
    in->position+=count;
    in->remaining-=count;
    return 1;
}

/* Port: free the archive copies that neither the display, a pending
   block nor the file still uses. */
static void release_films(const Movie *m)
{
    MovieInput *in=m->input;
    for (unsigned i=0;i<3;++i) {
        unsigned char *p=in->loaded[i];
        if (p && p!=m->data && p!=in->source && p!=in->next.data &&
            (!in->draw.status || p!=in->draw.next_data)) {
            free(p);
            in->loaded[i]=NULL;
        }
    }
}

/* F229 for the film of descriptor id. */
static int open_hnm_file(Movie *m,unsigned id,const char *name)
{
    MovieInput *in=m->input;
    if (id && id<FILMS && resident[id].data) {
        in->source=resident[id].data;
        in->source_size=resident[id].size;
        in->base=resident[id].base;
    } else {
        unsigned i=0;
        release_films(m);
        while (i<3 && in->loaded[i]) ++i;
        if (i==3) return 0;
        in->source=in->loaded[i]=archive_movie(name,&in->source_size,&in->base);
        if (!in->source) return 0;
    }
    in->source_id=id;
    return 1;
}

/* 1C9AC. Skip the FF padding following the palette terminator.
   With descriptor bit 2 set, the loop on disk starts after four
   frames which the resident copy holds. */
static void hnm_loop_directory(MovieInput *in,size_t header)
{
    const unsigned char *data=in->source;
    size_t at=2;
    while (at+2<=header) {
        unsigned first=data[at++],count=data[at++];
        if (first==255 && count==255) break;
        at+=3*(count ? count : 256);
    }
    while (at<header && data[at]==255) ++at;
    if (in->flags&4) at+=16;
    if (at+4>header) return;
    size_t offset=word(data+at)+((size_t)word(data+at+2)<<16);
    if (offset>in->source_size-header) return;
    in->loop_position=header+offset;
    in->loop_length=in->source_size-in->loop_position;
}

/* 1C93C. DC02 follows DC00, and DBFE takes the descriptor flags and
   ticks. The header palette is read past the ring cursors. */
static int read_hnm_header(MovieInput *in,unsigned *palette)
{
    if (in->source_size<2) return 0;
    unsigned length=word(in->source);
    if (length<4 || length>INPUT_SIZE || length>in->source_size ||
        !vga_load_palette(in->source+2,in->source+length,palette)) return 0;
    if (in->source_id) runtime.films.next=runtime.films.current=(uint16_t)in->source_id;
    in->flags=movie_flags(in->source_id);
    in->ticks=movie_ticks(in->source_id);
    in->position=length;
    in->remaining=in->source_size-length;
    if (in->source_id) hnm_loop_directory(in,length);
    in->next=(FilmSwitch){in->source,in->source_size,length,in->source_id};
    return 1;
}

/* 1CDA0. Stage the first frame at the far end with two bytes spare. */
static int load_first_hnm_block(MovieInput *in)
{
    if (!read_hnm_bytes(in,2)) return 0;
    unsigned length=word(in->bytes);
    if (length<2 || length>INPUT_SIZE-2) return 0;
    in->read=INPUT_SIZE-length-2;
    memmove(in->bytes+in->read,in->bytes,2);
    in->write=in->read+2;
    if (!read_hnm_bytes(in,length-2)) return 0;
    ++in->ahead;
    return 1;
}

/* 1CC0C. The length word stays at the old offset when the payload
   wraps. Both producer and consumer include the next word in the test. */
static void wrap_hnm_block(MovieInput *in,unsigned length)
{
    if (in->write+length>INPUT_SIZE) {
        in->limit=in->write;
        in->write=0;
    }
    in->pending=length-2;
    ++in->ahead;
}

/* 1CD8F and 1CC0C. */
static int begin_hnm_block(MovieInput *in)
{
    if (!read_hnm_bytes(in,2)) return 0;
    unsigned length=word(in->bytes+in->write-2);
    if (length<2 || length>INPUT_SIZE-2 || length-2>in->remaining) return 0;
    wrap_hnm_block(in,length);
    return 1;
}

/* 1CC2B. Keep the word at the end of the buffer free for a length.
   After wrapping, the writer must also stay clear of the reader. */
static int hnm_space(const MovieInput *in,unsigned count)
{
    if (in->write<in->read && in->write+count+0x12>in->read) return 0;
    return in->buffered+10+count<=in->limit;
}

/* 1CBC8..1CC02. Four ten-byte blocks point at the resident frames.
   Port: the far pointer is the offset in the resident member, and the
   recorded size validates the reference at decode, as at 1CD3C. */
static int write_hnm_references(MovieInput *in)
{
    size_t pos=word(in->source);
    for (unsigned i=0;i<4;++i) {
        if (pos+2>in->source_size || in->write>INPUT_SIZE-2) return 0;
        unsigned size=word(in->source+pos);
        if (size<2 || size>in->source_size-pos) return 0;
        in->bytes[in->write]=10;                      /* 1CBD6 */
        in->bytes[in->write+1]=0;
        in->write+=2;
        in->buffered+=2;
        wrap_hnm_block(in,10);                        /* 1CBDF */
        if (in->write>INPUT_SIZE-8) return 0;
        unsigned char *p=in->bytes+in->write;
        p[0]=p[1]='m';
        for (unsigned b=0;b<4;++b) p[2+b]=(unsigned char)(pos>>(b*8));
        p[6]=(unsigned char)size;
        p[7]=(unsigned char)(size>>8);
        in->write+=8;                                 /* 1CBFF */
        in->buffered+=8;
        in->pending=0;
        pos+=size;
    }
    return 1;
}

/* 1CB61. At the end of the loop, or at block DBEE, queue DC02 inside
   the ring: the same film from DBF6 again, a cached film from its
   1CEB0 range with DBFF kept, or else reopen it as 1C93C does. DBEC
   marks the last block before the consumer reaches it. Returns 1 to
   continue at 1CB00, 2 after 1CB45 and 0 without a new block. */
static int requeue_hnm_film(Movie *m)
{
    MovieInput *in=m->input;
    if (!(in->flags&1)) {                                 /* 1CB4C */
        in->status|=1;
        if (!in->buffered && !(in->status&2)) {           /* 1CB58 */
            in->status|=2;
            m->frame=0;                                   /* 1CA0B 1CE01 */
            reset_hnm_read_ahead(in);
        }
        return 0;
    }
    if (!hnm_space(in,0x1000)) return 0;
    unsigned last=in->ahead;
    reset_hnm_read_ahead(in);
    in->loop_after=last;                                  /* 1CB76 */
    in->interrupt=0;                                      /* 1CA9A */
    unsigned next=runtime.films.next;
    if (next!=runtime.films.current) {
        const char *name=movie_name(next);
        if (!name) { in->invalid=1; return -1; }
        if (next>=FILMS || !(movie_flags(next)&8) || !film_ranges[next].offset) {
            runtime.films.current=(uint16_t)next;         /* 1CB45 */
            if (!open_hnm_file(m,next,name) || !read_hnm_header(in,in->palette)) {
                in->invalid=1;
                return -1;
            }
            return 2;
        }
        runtime.films.current=(uint16_t)next;             /* 1CB93 */
        if (!open_hnm_file(m,next,name)) { in->invalid=1; return -1; }
        in->flags=movie_flags(next);
        in->loop_position=film_ranges[next].offset;
        in->loop_length=film_ranges[next].length;
    }
    in->position=in->loop_position;                       /* 1CBA0 */
    in->remaining=in->loop_length;
    in->next=(FilmSwitch){in->source,in->source_size,in->loop_position,in->source_id};
    if (in->flags&4) {
        in->next.offset=word(in->source);
        if (!write_hnm_references(in)) { in->invalid=1; return -1; }
        in->interrupt=0x80;                               /* 1CC04 */
    }
    return in->remaining ? 1 : 0;
}

/* 1CB1A. Collect the sector tail and one more sector per poll unless
   the high flag requests the entire block. */
static int read_hnm_blocks(Movie *m)
{
    MovieInput *in=m->input;
    while (!in->pending) {
        if (in->ahead==in->change_after || !in->remaining) { /* 1CB00 */
            int queued=requeue_hnm_film(m);
            if (queued!=1) return queued<0 ? -1 : queued ? 1 : 0;
            continue;                                     /* 1CC09 */
        }
        /* 1CB12 reads the length word without a 1CC2B test; the
           margins of the previous block's test leave room for it. */
        if (!begin_hnm_block(in)) { in->invalid=1; return -1; }
        break;
    }
    unsigned count=in->pending;
    unsigned sectors=((0u-(unsigned)(in->base+in->position))&0x7ff)+0x800;
    if (!(in->flags&0x80) && count>sectors) count=sectors;
    if (!hnm_space(in,count)) return 0;
    if (!read_hnm_bytes(in,count)) return -1;
    in->pending-=count;
    return 1;
}

/* 1CAA0 and 1CD3C. The block at DC10 is ready once DC1A holds all
   of it. Past block DBEC it belongs to the film 1CB61 queued. */
static const unsigned char *peek_hnm_block(Movie *m,PendingFrame *draw,size_t *size)
{
    MovieInput *in=m->input;
    if (!in || in->invalid || m->offset>m->size) return NULL;
    if (!m->frame) {
        if (!load_first_hnm_block(in)) return NULL;     /* 1CDA0 */
    } else {
        while (!in->buffered || in->buffered<word(in->bytes+in->read))
            if (read_hnm_blocks(m)<=0) return NULL;     /* 1CA76 */
    }
    draw->next_data=m->data;
    draw->next_size=m->size;
    draw->next_offset=m->offset;
    draw->next_descriptor=m->descriptor;
    if (m->frame && m->frame+1>(int)in->loop_after) {   /* 1CC72 */
        draw->next_data=in->next.data;
        draw->next_size=in->next.size;
        draw->next_offset=in->next.offset;
        draw->next_descriptor=in->next.descriptor;
    }
    unsigned length=word(in->bytes+in->read);
    unsigned payload=in->read+2;
    if (payload+length>INPUT_SIZE) payload=0;
    draw->block=length;
    draw->next_read=payload+length-2;
    *size=length-2;
    const unsigned char *frame=in->bytes+payload;
    if (length==10 && frame[0]=='m' && frame[1]=='m') {
        size_t pos=word(frame+2)+((size_t)word(frame+4)<<16);
        unsigned stored=word(frame+6);
        const unsigned char *data=draw->next_data;
        if (pos!=draw->next_offset || stored<2 || stored>draw->next_size-pos ||
            word(data+pos)!=stored) return NULL;
        length=stored;
        frame=data+pos+2;
        *size=length-2;
    }
    draw->next_offset+=length;
    return frame;
}

/* 1CC4E. Release the block and count the displayed frame. DBE8
   restarts at one on the first block past DBEC. After the first
   frame 1CA1B instead empties the ring at 1CA41. */
static void consume_hnm_block(Movie *m,const PendingFrame *draw)
{
    MovieInput *in=m->input;
    if (!m->frame) reset_hnm_input(in);
    else {
        in->buffered-=draw->block;
        in->read=draw->next_read;
    }
    if (++m->frame>(int)in->loop_after) {
        m->frame=1;
        in->loop_after=0xffff;
    }    m->shown=m->frame;                                   /* Port */
    m->data=draw->next_data;                             /* Port */
    m->size=draw->next_size;
    m->descriptor=draw->next_descriptor;
    m->offset=in->cursor=draw->next_offset;
}

/* 1CC85: active and draining both report zero. */
int movie_finished(const Movie *m)
{
    return m->input && m->offset==m->input->cursor ?
           m->input->status>1 : m->offset==m->size;
}

void movie_close(Movie *m)
{
    if (m->input) {
        free(m->input->draw.decoded);
        for (unsigned i=0;i<3;++i) free(m->input->loaded[i]);
    }
    free(m->input);
    memset(m, 0, sizeof *m);
}

/* 1C92B. DC00 is the descriptor, 1CA01 closes the previous stream,
   1CE1A and 1CE01 reset the ring and counts, and 1C93C opens the file. */
static int open_movie(Movie *m,unsigned id,const char *name,unsigned *palette)
{
    movie_close(m);
    MovieInput *in=m->input=calloc(1,sizeof *m->input);
    if (!in) return 0;
    in->palette=palette;
    reset_hnm_input(in);
    reset_hnm_read_ahead(in);
    if (!open_hnm_file(m,id,name) || !read_hnm_header(in,palette)) {
        movie_close(m);
        return 0;
    }
    m->data=in->source;
    m->size=in->source_size;
    m->offset=in->cursor=in->position;
    m->descriptor=0;
    in->status=in->remaining ? 0 : 3;
    return 1;
}

int movie_open(Movie *m, const char *name, unsigned *palette)
{
    unsigned id=1;
    while (id<FILMS && strcmp(name,movie_name(id))) ++id;
    return open_movie(m,id<FILMS ? id : 0,name,palette);
}

/* 1C921 and 1C92B. The descriptor selects the drawing routine as
   well as the archive entry. */
int movie_open_id(Movie *m,unsigned id,unsigned *palette)
{
    const char *name=movie_name(id);
    if (!name || !open_movie(m,id,name,palette)) return 0;
    m->descriptor=m->input->next.descriptor=id;
    return 1;
}

/* 1AA70. Each slot has six bytes of block header before its PCM.
   1AA0F discards the VOC file header once, on the first SD chunk. */
typedef struct {
    unsigned length;
    unsigned char bytes[65536+6];
} MovieSound;

static int copy_movie_sound(MovieSound *slot,const unsigned char *chunk,unsigned offset)
{
    unsigned length=word(chunk+2);
    if (length<4) return 0;
    slot->length=length-4;
    memcpy(slot->bytes+offset,chunk+4,slot->length);
    return 1;
}

static int start_movie_sound(MovieSound *slots,const unsigned char *chunk)
{
    if (!copy_movie_sound(slots,chunk,0) || slots[0].length<32) return 0;
    unsigned char *p=slots[0].bytes;
    if (memcmp(p,"Creative Voice File",19) || word(p+20)!=26 ||
        p[26]!=1 || p[30]!=166 || p[31]) return 0;
    slots[1].length=slots[0].length-=32;
    memmove(p,p+26,slots[0].length+6);
    memcpy(slots[1].bytes,p,6);
    memset(slots[1].bytes+6,0x80,slots[1].length);
    return 1;
}

/* 1A9F4 alternates slots after submitting each buffer. The host consumes
   the submitted samples as one stream. DMA priming is not audible PCM. */
unsigned char *movie_voice(const Movie *m,size_t *length)
{
    size_t pos=word(m->data),used=0;
    unsigned char *pcm=NULL;
    MovieSound *slots=NULL;
    unsigned slot=0;
    *length=0;
    while (m->size-pos>=6) {
        const unsigned char *p=m->data+pos;
        unsigned frame=word(p),chunk=word(p+4);
        if (frame<6 || frame>m->size-pos || memcmp(p+2,"sd",2) ||
            chunk<4 || chunk>frame-2) break;
        if (!slots) {
            slots=malloc(2*sizeof *slots);
            if (!slots || !start_movie_sound(slots,p+2) || !(pcm=malloc(m->size))) {
                free(slots);
                return NULL;
            }
        } else if (!copy_movie_sound(slots+slot,p+2,6)) break;
        memcpy(pcm+used,slots[slot].bytes+6,slots[slot].length);
        used+=slots[slot].length;
        slot^=1;
        pos+=frame;
    }
    free(slots);
    *length=used;
    return pcm;
}

static int draw_frame(unsigned char *screen, const unsigned char *p, size_t left,
                      unsigned flags, unsigned w, unsigned h, int transparent, unsigned descriptor)
{
    unsigned x = 0, y = 0;
    if (!(flags & 4)) {
        if (left < 4)
            return 0;
        x = word(p);
        y = word(p + 2);
        p += 4;
        left -= 4;
    }
    /* 1CCE3 selects DNVGA:0133 for Irulan and replay clips. The
       origin is in screen pixels. Each sample advances two pixels and
       each source row advances two scanlines, leaving the gaps intact. */
    if (descriptor>=25) {
        if (x+2*w>321 || y+2*h>201 || left<w*h) return 0;
        for (unsigned row=0;row<h;++row)
            for (unsigned col=0;col<w;++col)
                screen[(y+2*row)*320+x+2*col]=*p++;
        return 1;
    }
    if (x + w > 320 || y + h > 200)
        return 0;
    screen += y * 320 + x;
    while (h--) {
        unsigned col = 0;
        while (col < w) {
            unsigned count = w, repeat = 0, i;
            if (flags & 128) {
                unsigned code;
                if (!left)
                    return 0;
                code = *p++;
                --left;
                repeat = code & 128;
                count = repeat ? 257 - code : code + 1;
            }
            if (count > w - col || left < (repeat ? 1 : count))
                return 0;
            for (i = 0; i < count; ++i) {
                unsigned char c = p[repeat ? 0 : i];
                if (c || !transparent)
                    screen[col + i] = c;
            }
            col += count;
            p += repeat ? 1 : count;
            left -= repeat ? 1 : count;
        }
        if (h)
            screen += 320;
    }
    return 1;
}

/* 1CA8F. Read the next block with DBB5 set only for the duration of
   a high-bit refill. The host runs callbacks and disk I/O serially. */
static int refill_hnm(Movie *m)
{
    MovieInput *in=m->input;
    in->interrupt=in->flags&0x80;
    int result=read_hnm_blocks(m);
    in->interrupt=0;
    return result;
}

/* 1CAA0 and 1CCF4. Decode into DC16 before checking the clock. Keep
   colour ranges in the pinned input block until 1CA86. No additional
   producer may overwrite that block while a draw is pending. */
static int decode_hnm_frame(Movie *m,PendingFrame *draw)
{
    size_t size;
    const unsigned char *p=peek_hnm_block(m,draw,&size);
    if (!p) return -1;
    draw->header=p;
    while (size>=4 && (!memcmp(p,"sd",2) || !memcmp(p,"pl",2))) {
        unsigned length=word(p+2);
        if (length<4 || length>size || (p[0]=='p' && length==4)) return -1;
        if (p[0]=='s' && mixer_has_voice()) draw->sound=p; /* 1CD13 1AE2F, 1CD18 DC1C */
        size-=length;
        p+=length;
    }
    draw->prefix=(size_t)(p-draw->header);
    if (size<4) return size ? -1 : 1;
    draw->width=word(p)&511;
    draw->height=p[2];
    draw->flags=p[1];
    draw->transparent=p[3]==255;
    if (!draw->width || !draw->height) return 1;
    draw->pixels=p+4;
    draw->length=size-4;
    if (draw->flags&2) {
        draw->decoded=hsq_unpack(draw->pixels,draw->length,&draw->length);
        if (!draw->decoded) return -1;
        draw->pixels=draw->decoded;
    }
    return 1;
}

/* 1CA60. The device waits are supplied by the scene or event owner.
   Repeated early polls leave both the displayed frame and DAC alone. */
int movie_prepare(Movie *m)
{
    MovieInput *in=m->input;
    if (!in) return m->offset==m->size ? 0 : -1;
    PendingFrame *draw=&in->draw;
    if (!draw->status && movie_finished(m)) return 0;
    if (m->frame && (in->flags&0x80) && refill_hnm(m)<0) return -1; /* 1CA6E */
    if (draw->status) return draw->status;               /* 1CAA0 DC16 */
    draw->status=decode_hnm_frame(m,draw);
    return draw->status;
}

/* 1CA8F. The poll 1CA60 makes while the clock is not due. */
int movie_poll(Movie *m)
{
    int result=movie_prepare(m);
    return result>0 ? refill_hnm(m) : result;
}

/* 1CA80..1CA8C. Publish palette, pixels and displayed cursor together.
   After the first frame 1CA1B gives the input fifty polls unless the
   credits flag is set. Later frames get one refill on return. */
static int show_hnm_frame(Movie *m,unsigned char *screen,unsigned *palette)
{
    PendingFrame *draw=&m->input->draw;
    for (size_t i=0;i<draw->prefix;) {
        const unsigned char *p=draw->header+i;
        unsigned length=word(p+2);
        if (p[0]=='p' && !vga_load_palette(p+4,p+length,palette)) return -1;
        i+=length;
    }
    if (draw->pixels && !draw_frame(screen,draw->pixels,draw->length,draw->flags,
                                    draw->width,draw->height,draw->transparent,
                                    draw->next_descriptor)) return -1;
    int before=m->frame;
    consume_hnm_block(m,draw);                           /* 1CA8C */
    free(draw->decoded);
    memset(draw,0,sizeof *draw);
    release_films(m);
    unsigned polls=before ? 1 : (m->input->flags&0x40) ? 0 : 50;
    while (polls-- && refill_hnm(m)>0) {}
    return before!=m->frame; /* 1C9F4 */
}

int movie_next(Movie *m,unsigned char *screen,unsigned *palette)
{
    int result=movie_prepare(m);
    return result==1 ? show_hnm_frame(m,screen,palette) : result;
}

/* DS 3811h and 3819h, the two blocks that 1AA0F and 1A9F4 fill from
   the SD chunks, and [3824h], the one 1A9F4 fills next. Byte 6 of a
   block is set by 1AA70 and cleared by the driver once it has played
   the block. Port: the sound driver's side is a queue of the started
   (3991h) and submitted (39A1h) blocks, played at the 11111 Hz of the
   VOC header (byte 30 is 166) against the 200 Hz IRQ 0, 10000/180
   samples a tick. check_montage.py drives the DOS blocks the same way. */
enum { FILM_QUEUE=8 };
static struct { unsigned length; int busy; } film_blocks[2];
static unsigned film_next, film_queue[FILM_QUEUE], film_queued, film_position, film_samples;

/* 3995h through 1AC14. */
void movie_sound_stop(void)
{
    film_queued=film_position=0;
}

/* 39A1h. A full queue drops the block, which then stays busy. */
static void submit_film_block(unsigned slot)
{
    if (film_queued<FILM_QUEUE) film_queue[film_queued++]=slot;
}

/* Port: one IRQ 0 of the sound driver. */
void movie_sound_tick(void)
{
    film_samples+=10000;
    unsigned n=film_samples/180;
    film_samples%=180;
    while (film_queued) {
        unsigned slot=film_queue[0], left=film_blocks[slot].length-film_position;
        if (n<left) {
            film_position+=n;
            return;
        }
        n-=left;
        film_blocks[slot].busy=0;
        memmove(film_queue,film_queue+1,--film_queued*sizeof *film_queue);
        film_position=0;
    }
}

/* Port: the busy bytes 3817h and 381Fh. */
int movie_sound_busy(unsigned slot)
{
    return slot<2 && film_blocks[slot].busy;
}

/* 1AA0F. Without an SD chunk (DC1C = FFFFh) nothing starts. 1AC14
   stops the driver, 3811h gets the first chunk less its 32-byte VOC
   header (1AA70 marks it busy), 3819h as many bytes of silence (80h),
   left free; 3991h starts 3819h and 39A1h queues 3811h. */
static void start_film_sound(const unsigned char *chunk)
{
    if (!chunk) return;
    movie_sound_stop();                                  /* 1AA1A */
    film_blocks[0].busy=film_blocks[1].busy=0;           /* 1AA1D */
    unsigned length=word(chunk+2)-4u;                    /* 1AA2D */
    film_blocks[0].length=film_blocks[1].length=(length-32)&0xffff; /* 1AA30 */
    film_blocks[0].busy=1;
    film_next=1;                                         /* 1AA60 */
    film_queue[0]=1;                                     /* 1AA64 3991h */
    film_queued=1;
    film_position=0;
    submit_film_block(0);                                /* 1AA6B 39A1h */
}

/* 1A9F4. 1AA70 fills block [3824h] from DC1C and marks it busy, 39A1h
   submits it and [3824h] moves to the other block. */
static void submit_film_sound(const unsigned char *chunk)
{
    film_blocks[film_next].length=word(chunk+2)-4u;      /* 1AA7A */
    film_blocks[film_next].busy=1;                       /* 1AA8D */
    submit_film_block(film_next);                        /* 1AA00 */
    film_next^=1;                                        /* 1AA0A */
}

/* 1CA1B start_hnm: open the descriptor, decode its first frame
   (1CCF4), start its sound (1AA0F), show it with the fifty polls
   (1CC96), then 1CA59 starts the clock DC22 at CE7A. */
int movie_start(Movie *m,unsigned id,unsigned char *screen,unsigned *palette)
{
    if (!movie_open_id(m,id,palette) || movie_prepare(m)!=1) {
        movie_close(m);
        return 0;
    }
    start_film_sound(m->input->draw.sound);              /* 1CA37 */
    if (show_hnm_frame(m,screen,palette)!=1) {
        movie_close(m);
        return 0;
    }
    m->input->clock=(uint16_t)runtime.ticks;              /* 1CA59 */
    return 1;
}

/* 1CA60 update_hnm. 1CA65 returns once 1CA01 has closed the file.
   1CAD4 shows the decoded frame once CE7A-DC22 reaches DBFF and
   restarts DC22 at 1CA59; otherwise 1CA8F gives one 1CB1A. A frame
   with an SD chunk is due instead once its block is free (1CAF0),
   which 1A9F4 then fills, without the clock. */
int movie_update(Movie *m,unsigned char *screen,unsigned *palette)
{
    if (!m->input || (m->input->status&2)) return 0;    /* 1CA60 35A6 */
    MovieInput *in=m->input;
    PendingFrame *draw=&in->draw;
    int fresh=!draw->status;
    int result=movie_prepare(m);                         /* 1CA67..1CA79 */
    if (result<=0) return result;
    if (fresh && (draw->flags&4) && draw->pixels) {      /* 1CD54 */
        /* 1CD59: a full page block unpacks straight into DBDA as it
           is decoded, before the clock is due; 1CCB3 skips its blit. */
        if (!draw_frame(screen,draw->pixels,draw->length,draw->flags,draw->width,
                        draw->height,draw->transparent,draw->next_descriptor)) return -1;
        draw->pixels=NULL;
    }
    if (draw->sound) {                                   /* 1CAD4 DC1C */
        if (film_blocks[film_next].busy)                 /* 1CAF0 */
            return refill_hnm(m)<0 ? -1 : 0;             /* 1CA8F */
        submit_film_sound(draw->sound);                  /* 1CAFB */
        return show_hnm_frame(m,screen,palette);
    }
    uint16_t now=(uint16_t)runtime.ticks;
    if ((uint16_t)(now-in->clock)<in->ticks)             /* 1CADA */
        return refill_hnm(m)<0 ? -1 : 0;                 /* 1CA8F */
    in->clock=now;                                       /* 1CAEB 1CA59 */
    return show_hnm_frame(m,screen,palette);
}

/* 1C9F4 poll_hnm_frame_change: 1CA60, then whether DBE8 moved. */
int movie_frame_changed(Movie *m,unsigned char *screen,unsigned *palette)
{
    int before=m->frame;
    if (movie_update(m,screen,palette)<0) return -1;
    return m->frame!=before;
}
