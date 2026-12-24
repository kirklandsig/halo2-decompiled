/* One piece of the game's compressed music: the container's header and
   packets, read through the game's callback, and the sound the host's
   decoder makes of its blocks.

   The container, as its public description gives it: a header of objects,
   each a 16-byte name and a 64-bit size, of which two matter (the file's
   properties, with the packets' size, and the stream's, with the wave
   format), then the data object's 50 bytes and the packets. A packet has
   a few bytes of error correction, two bytes that say how wide its other
   fields are, its padding, a time, and one payload or several, each a
   part of a block. The game's own music (every piece in the data: five
   whole tracks of the menus and 480 shorter pieces) has one block a
   packet; blocks in parts and several to a packet are read too. The data
   is the player's, so every length is held against what is there. */
#include "music.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

enum { header_least = 30, header_most = 65536, packet_most = 65536, block_most = 65536, object_head = 24,
       data_head = 50, silent_most = 65536 };
enum { longest_quiet = 6 * 3600 * music_rate };

struct sound_music {
    port_wma_read_callback read;
    void *context;
    DWORD offset;            /* the next packet */
    int known;               /* the header has been looked at */
    int plain;               /* not the container: its bytes counted as silence, as before there was a decoder */
    int ended;
    struct sound_music_form form;
    unsigned stream, packet; /* the stream's number and the packets' size */
    void *decoder;
    struct sound_music_pairs sound;
    unsigned given;          /* the pairs of SOUND already given */
    double lasts;            /* the piece's length in pairs, as its header says it (0: it does not) */
    unsigned quiet;          /* with nothing to decode it: the pairs of silence still to give */
    unsigned number, filled, size; /* the block being put together */
    uint8_t *block, *bytes;  /* its bytes, and a packet's */
};

static pthread_once_t once = PTHREAD_ONCE_INIT;
static int usable;

static void prepare(void)
{
    const char *missing = sound_music_host.load();
    usable = !missing;
    if (missing)
        fprintf(stderr, "sound: music: the game's music is silent: %s\n", missing);
}

void sound_music_prepare(void)
{
    pthread_once(&once, prepare);
}

int16_t (*sound_music_room(struct sound_music_pairs *sound, unsigned count))[2]
{
    /* room for one at least: a decoder may have nothing to give yet, which is no failure */
    if (!sound->pairs || count > sound->capacity - sound->count) {
        unsigned capacity = sound->count + count + !count;
        void *grown = count < 1u << 24 ? realloc(sound->pairs, capacity * sizeof(*sound->pairs)) : NULL;
        if (!grown)
            return NULL;
        sound->pairs = grown;
        sound->capacity = capacity;
    }
    return sound->pairs + sound->count;
}

int16_t sound_music_sample(double value)
{
    value *= 32768;
    return (int16_t)(value >= 32767 ? 32767 : value <= -32768 ? -32768 : value == value ? lrint(value) : 0);
}

/* COUNT bytes at OFFSET copied out through the game's callback: how many
   there were. */
#ifdef PORT_APP
struct port_read
{
	struct sound_music *music;
	DWORD offset, count, got, data;
};

static void port_read_on_stack(void *argument)
{
	struct port_read *r = argument;
	/* The output word, too, must be on the borrowed stack. */
	PORT_ADDRESS(void *) data = 0;
	PORT_APP_WORD(r->music->context);
	PORT_APP_WORD(&data);
	r->got = r->music->read(r->music->context, r->offset, r->count, &data);
	r->data = data;
}

static DWORD port_app_read(struct sound_music *m, DWORD offset, DWORD count, DWORD *data)
{
	struct port_read r = {m, offset, count};
	port_app_callback(port_read_on_stack, &r);
	*data = r.data;
	return r.got;
}
#endif

static unsigned take(struct sound_music *m, DWORD offset, uint8_t *out, unsigned count)
{
    unsigned done = 0;
    while (done < count) {
        PORT_ADDRESS(void *) data = 0;
#ifdef PORT_APP
		DWORD got = port_app_read(m, offset + done, count - done, &data);
#else
        DWORD got = m->read(m->context, offset + done, count - done, &data);
#endif
        if (!data || !got)
            break;
        if (got > count - done)
            got = count - done;
        memcpy(out + done, PORT_LOAD(void *, data), got);
        done += got;
    }
    return done;
}

static unsigned long little(const uint8_t *p, unsigned bytes)
{
    unsigned long value = 0;
    for (unsigned i = 0; i < bytes; ++i)
        value |= (unsigned long)p[i] << (8 * i);
    return value;
}

/* The names of the container, its two header objects and an audio stream. */
static const uint8_t container_name[16] = {0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
                                           0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c};
static const uint8_t file_name[16] = {0xa1, 0xdc, 0xab, 0x8c, 0x47, 0xa9, 0xcf, 0x11,
                                      0x8e, 0xe4, 0x00, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t stream_name[16] = {0x91, 0x07, 0xdc, 0xb7, 0xb7, 0xa9, 0xcf, 0x11,
                                        0x8e, 0xe6, 0x00, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t audio_name[16] = {0x40, 0x9e, 0x69, 0xf8, 0x4d, 0x5b, 0xcf, 0x11,
                                       0xa8, 0xfd, 0x00, 0x80, 0x5f, 0x5c, 0x44, 0x2b};

/* The two objects, from the header's bytes: 1 when both are there and of
   the form the game's music has. */
static int read_header(struct sound_music *m, const uint8_t *header, unsigned size)
{
    int file = 0, stream = 0;
    for (unsigned at = header_least; size - at >= object_head;) {
        const uint8_t *object = header + at, *body = object + object_head;
        unsigned long length = little(object + 16, 4);
        if (little(object + 20, 4) || length < object_head || length > size - at)
            break;
        length -= object_head;
        if (!memcmp(object, file_name, 16) && length >= 80) {
            m->packet = little(body + 68, 4);
            /* in ten-millionths of a second, with the milliseconds before its start counted in */
            m->lasts = ((little(body + 40, 4) + little(body + 44, 4) * 4294967296.0) * 1e-7 -
                        (little(body + 56, 4) + little(body + 60, 4) * 4294967296.0) * 1e-3) * music_rate;
            file = m->packet > 16 && m->packet <= packet_most && little(body + 72, 4) == m->packet;
        } else if (!memcmp(object, stream_name, 16) && length >= 54 + 28 && !memcmp(body, audio_name, 16) && !stream) {
            const uint8_t *wave = body + 54;
            unsigned long wave_bytes = little(body + 40, 4), spread = little(body + 44, 4);
            m->stream = little(body + 48, 2) & 127;
            m->form.channels = little(wave + 2, 2);
            m->form.rate = little(wave + 4, 4);
            m->form.bytes_a_second = little(wave + 8, 4);
            m->form.block = little(wave + 12, 2);
            memcpy(m->form.settings, wave + 18, sizeof(m->form.settings));
            stream = wave_bytes >= 28 && wave_bytes <= length - 54 && little(wave, 2) == music_kind &&
                     little(wave + 16, 2) >= music_settings_bytes && m->form.rate == music_rate &&
                     (m->form.channels == 1 || m->form.channels == 2) && m->form.block && m->form.bytes_a_second &&
                     /* blocks spread over packets (a span above 1) are not read */
                     (!spread || (spread <= length - 54 - wave_bytes && wave[wave_bytes] <= 1));
        }
        at += object_head + length;
    }
    return file && stream;
}

/* At the first read: the header, the packets' place and the decoder. */
static void open_music(struct sound_music *m)
{
    uint8_t head[header_least];
    m->known = 1;
    m->plain = 1;
    if (take(m, 0, head, 16) < 16 || memcmp(head, container_name, 16) || take(m, 0, head, sizeof(head)) < sizeof(head))
        return;
    m->plain = 0;
    m->ended = 1; /* until everything it needs is there */
    unsigned long size = little(head + 16, 4);
    if (little(head + 20, 4) || size < header_least || size > header_most)
        return;
    uint8_t *header = malloc(size);
    int good = header && take(m, 0, header, size) == size && read_header(m, header, size);
    free(header);
    if (!good) {
        static int told;
        if (!told++)
            fputs("sound: music: a piece in a form the port does not read, left out. Copy the maps folder of your "
                  "own copy of the game again\n", stderr);
        return;
    }
    m->offset = size + data_head;
    m->bytes = malloc(m->packet);
    m->block = malloc(block_most);
    m->ended = !m->bytes || !m->block;
    if (m->ended)
        return;
    int plays = sound_output_active(); /* if not, the time alone counts */
    if (plays)
        sound_music_prepare();
    if (plays && usable) {
        static int told;
        m->decoder = sound_music_host.open(&m->form);
        if (!m->decoder && !told++)
            fprintf(stderr, "sound: music: %s does not take the game's music, the music is silent. Install your "
                    "system's newest one\n",
                    sound_music_host.name);
    }
    if (!m->decoder && m->lasts >= 1 && m->lasts < longest_quiet)
        m->quiet = (unsigned)m->lasts;
}

static void add_silence(struct sound_music *m, unsigned pairs)
{
    int16_t (*room)[2] = sound_music_room(&m->sound, pairs);
    if (room) {
        memset(room, 0, pairs * sizeof(*room));
        m->sound.count += pairs;
    }
}

/* A whole block: decoded, or with no decoder (or one that could not) the
   time it lasts in silence. */
static void whole_block(struct sound_music *m, const uint8_t *block, unsigned bytes)
{
    unsigned before = m->sound.count;
    if (m->decoder && sound_music_host.decode(m->decoder, block, bytes, &m->sound))
        return;
    m->sound.count = before;
    double pairs = (double)bytes * m->form.rate / m->form.bytes_a_second;
    add_silence(m, pairs < silent_most ? (unsigned)pairs : silent_most);
}

/* A part of block NUMBER, of SIZE bytes in all, that begins at AT. A part
   that does not follow the one before it leaves the block out. */
static void block_part(struct sound_music *m, unsigned number, unsigned long size, unsigned long at,
                       const uint8_t *part, unsigned bytes)
{
    if (!at) {
        m->number = number;
        m->filled = 0;
        m->size = size && size <= block_most ? size : 0;
    }
    if (!m->size || number != m->number || at != m->filled || bytes > m->size - m->filled) {
        m->size = 0;
        return;
    }
    memcpy(m->block + m->filled, part, bytes);
    m->filled += bytes;
    if (m->filled == m->size) {
        /* a block object may hold several of the decoder's blocks */
        unsigned step = m->form.block <= m->size ? m->form.block : m->size;
        for (unsigned from = 0; m->size - from >= step; from += step)
            whole_block(m, m->block + from, step);
        m->size = 0;
    }
}

/* A field of a packet, as wide as two bits say (none, a byte, two, four);
   *GOOD falls to 0 when the packet ends first. */
struct cursor { const uint8_t *at, *end; int good; };
static unsigned long field(struct cursor *c, unsigned width)
{
    unsigned bytes = (width & 3) == 3 ? 4 : width & 3;
    if ((unsigned)(c->end - c->at) < bytes) {
        c->good = 0;
        return 0;
    }
    c->at += bytes;
    return little(c->at - bytes, bytes);
}

static void payload(struct sound_music *m, struct cursor *c, unsigned widths, int several, unsigned length_width)
{
    unsigned stream = (unsigned)field(c, 1) & 127, number = (unsigned)field(c, widths >> 4);
    unsigned long at = field(c, widths >> 2), copied = field(c, widths), size = 0;
    const uint8_t *more = c->at;
    if (!c->good || copied > (unsigned long)(c->end - c->at)) {
        c->good = 0;
        return;
    }
    if (copied >= 8)
        size = little(more, 4);
    c->at += copied;
    unsigned long bytes = several ? field(c, length_width) : (unsigned long)(c->end - c->at);
    if (!c->good || bytes > (unsigned long)(c->end - c->at)) {
        c->good = 0;
        return;
    }
    if (stream == m->stream && copied == 1) {
        /* several small blocks, each after its own length (AT is a time) */
        const uint8_t *part = c->at, *end = c->at + bytes;
        while (part < end && *part && *part <= end - part - 1) {
            block_part(m, number++, *part, 0, part + 1, *part);
            part += 1 + *part;
        }
    } else if (stream == m->stream && bytes) {
        block_part(m, number, size, at, c->at, (unsigned)bytes);
    }
    c->at += bytes;
}

/* The next packet's sound; the end when there is none. A piece nothing
   decodes is its length in silence, by its header: its blocks' own time by
   their bytes comes to half as long again for the short pieces, whose last
   blocks are mostly filling. */
static void next_packet(struct sound_music *m)
{
    if (m->quiet) {
        unsigned pairs = m->quiet < silent_most ? m->quiet : silent_most;
        add_silence(m, pairs);
        m->quiet -= pairs;
        m->ended = !m->quiet;
        return;
    }
    struct cursor c = {m->bytes, m->bytes + m->packet, 1};
    if (take(m, m->offset, m->bytes, m->packet) < m->packet) {
        if (m->decoder)
            sound_music_host.decode(m->decoder, NULL, 0, &m->sound);
        m->ended = 1;
        return;
    }
    m->offset += m->packet;
    if (*c.at & 0x80)
        c.at += 1 + (*c.at & 15);
    unsigned kinds = (unsigned)field(&c, 1), widths = (unsigned)field(&c, 1);
    unsigned long length = field(&c, kinds >> 5);
    field(&c, kinds >> 1);
    unsigned long padding = field(&c, kinds >> 3);
    field(&c, 3); /* its time and its length in time */
    field(&c, 2);
    if (!c.good)
        return;
    /* a packet shorter than the packets' size is filled up after its end */
    unsigned long used = (unsigned long)(c.at - m->bytes), size = length && length < m->packet ? length : m->packet;
    if (size < used || padding > size - used)
        return;
    c.end = m->bytes + size - padding;
    if (kinds & 1) {
        unsigned many = (unsigned)field(&c, 1);
        for (unsigned i = 0; i < (many & 63) && c.good; ++i)
            payload(m, &c, widths, 1, many >> 6);
    } else {
        payload(m, &c, widths, 0, 0);
    }
}

struct sound_music *sound_music_start(port_wma_read_callback read, void *context)
{
    struct sound_music *m = calloc(1, sizeof(*m));
    if (m) {
        m->read = read;
        m->context = context;
    }
    return m;
}

/* As the stand-in gave it before there was a decoder: a byte of silence
   for each byte there is, the last read filled up. */
static unsigned read_plain(struct sound_music *m, BYTE *out, unsigned bytes)
{
    PORT_ADDRESS(void *) source = 0;
#ifdef PORT_APP
	DWORD got = port_app_read(m, m->offset, bytes, &source);
#else
    DWORD got = m->read(m->context, m->offset, bytes, &source);
#endif
    m->ended = !source || got < bytes;
    if (!source || !got)
        return 0;
    m->offset += got < bytes ? got : bytes;
    memset(out, 0, bytes);
    return bytes;
}

unsigned sound_music_read(struct sound_music *m, BYTE *out, unsigned bytes)
{
    unsigned done = 0;
    if (!m->known)
        open_music(m);
    if (m->plain)
        return m->ended || !bytes ? 0 : read_plain(m, out, bytes);
    bytes -= bytes % sizeof(*m->sound.pairs);
    while (done < bytes) {
        if (m->given == m->sound.count) {
            m->given = m->sound.count = 0;
            if (m->ended)
                break;
            next_packet(m);
            continue;
        }
        unsigned pairs = (bytes - done) / sizeof(*m->sound.pairs), left = m->sound.count - m->given;
        pairs = pairs < left ? pairs : left;
        memcpy(out + done, m->sound.pairs + m->given, pairs * sizeof(*m->sound.pairs));
        m->given += pairs;
        done += pairs * sizeof(*m->sound.pairs);
    }
    return done;
}

void sound_music_end(struct sound_music *m)
{
    if (m->decoder)
        sound_music_host.close(m->decoder);
    free(m->sound.pairs);
    free(m->bytes);
    free(m->block);
    free(m);
}
