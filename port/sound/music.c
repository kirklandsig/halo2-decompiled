/* Reads an ASF container through the game's callback, assembles Windows
   Media Audio (WMA) blocks from its packets and passes them to the host
   decoder for decoder.c.

   Start at sound_music_read. On the first read, open_music checks the
   header. next_packet reads the packets and block_part assembles the
   blocks. Without a decoder, the reader supplies silence for the
   duration of the music. For unrecognized input, read_plain counts
   input bytes as silence instead.

   The first header object starts 30 bytes into the container.
   Each header object starts with a 16-byte name and a 64-bit size.
   The file properties give the packet size. The stream properties give
   the audio format. Packets follow the data object's 50-byte header.

   The game's five menu tracks and 480 shorter pieces have one block per
   packet. The reader also accepts several blocks in a packet or a block
   split across packets. Check lengths against the available data. */
#include "music.h"
#include "bytes.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

enum { container_head = 30, object_head = 24, data_head = 50 };
enum { header_most = 65536, packet_most = 65536, block_most = 65536, silent_most = 65536 };
enum { error_correction = 0x80, correction_length_mask = 0x0f, correction_prefix_max = 1 + correction_length_mask };
enum { stream_number_mask = 0x7f };
enum { longest_quiet = 6 * 3600 * music_rate };
enum { additional_pairs_limit = 1u << 24 }; /* exclusive, per allocation request */

struct sound_music {
    port_wma_read_callback read;
    void *context;
    DWORD offset;            /* the next packet */
    int header_checked;
    int plain;               /* unrecognized container, count its bytes as silence */
    int ended;
    struct sound_music_form form;
    unsigned stream, packet_bytes;
    void *decoder;
    struct sound_music_pairs sound;
    unsigned given;          /* the pairs of SOUND already given */
    double duration_pairs;   /* stereo pairs in the header, zero if unspecified */
    unsigned quiet;          /* with nothing to decode it: the pairs of silence still to give */
    unsigned number, filled, size; /* the block being put together */
    uint8_t *block, *packet_data;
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
    /* A decoder may have no pairs ready yet. For a zero request, allocate
       one pair if there is no buffer. Otherwise the returned pointer may
       be just past the buffer. Either result counts as success. */
    if (!sound->pairs || count > sound->capacity - sound->count) {
        unsigned capacity = sound->count + count + !count;
        void *grown = count < additional_pairs_limit ? realloc(sound->pairs, capacity * sizeof(*sound->pairs)) : NULL;
        if (!grown)
            return NULL;
        sound->pairs = grown;
        sound->capacity = capacity;
    }
    return sound->pairs + sound->count;
}

/* Round a decoded sample to 16 bits, clipping at full scale and treating NaN as silence. */
int16_t sound_music_sample(double value)
{
    value *= 32768;
    if (value >= 32767)
        return 32767;
    if (value <= -32768)
        return -32768;
    return isnan(value) ? 0 : (int16_t)lrint(value);
}

/* In the app, the game needs a 32-bit address for the callback's output
   word. Put it on the stack supplied by port_app_callback. */
#ifdef PORT_APP
struct port_read
{
	struct sound_music *music;
	DWORD offset, count, got, data;
};

static void port_read_on_stack(void *argument)
{
	struct port_read *r = argument;
	/* The output word, too, needs a 32-bit address. */
	PORT_ADDRESS(void *) data = 0;
	PORT_APP_WORD(r->music->context);
	PORT_APP_WORD(&data);
	r->got = r->music->read(r->music->context, r->offset, r->count, &data);
	r->data = data;
}
#endif

/* Ask the game once for COUNT bytes and return its count. Past the end,
   the game can return a positive count with *DATA set to NULL. */
static DWORD read_once(struct sound_music *m, DWORD offset, DWORD count, PORT_ADDRESS(void *) *data)
{
#ifdef PORT_APP
    struct port_read r = {m, offset, count};
    port_app_callback(port_read_on_stack, &r);
    *data = r.data;
    return r.got;
#else
    return m->read(m->context, offset, count, data);
#endif
}

/* Copy up to COUNT bytes from OFFSET into OUT and return the number
   copied. The game's callback may supply only part of a packet per call. */
static unsigned take(struct sound_music *m, DWORD offset, uint8_t *out, unsigned count)
{
    unsigned done = 0;
    while (done < count) {
        PORT_ADDRESS(void *) data = 0;
        DWORD got = read_once(m, offset + done, count - done, &data);
        if (!data || !got)
            break;
        if (got > count - done)
            got = count - done;
        memcpy(out + done, PORT_LOAD(void *, data), got);
        done += got;
    }
    return done;
}

/* The names of the container, the two header objects we use and an audio stream. */
static const uint8_t container_name[16] = {0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
                                           0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c};
static const uint8_t file_name[16] = {0xa1, 0xdc, 0xab, 0x8c, 0x47, 0xa9, 0xcf, 0x11,
                                      0x8e, 0xe4, 0x00, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t stream_name[16] = {0x91, 0x07, 0xdc, 0xb7, 0xb7, 0xa9, 0xcf, 0x11,
                                        0x8e, 0xe6, 0x00, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t audio_name[16] = {0x40, 0x9e, 0x69, 0xf8, 0x4d, 0x5b, 0xcf, 0x11,
                                       0xa8, 0xfd, 0x00, 0x80, 0x5f, 0x5c, 0x44, 0x2b};

/* Reads an unsigned 64-bit little-endian time as a double for conversion to seconds. */
static double read_time(const uint8_t *bytes)
{
    return sound_le32(bytes) + sound_le32(bytes + 4) * 4294967296.0;
}

/* Reads the file and stream properties. Returns 1 when both match the game's music format. */
static int read_header(struct sound_music *m, const uint8_t *header, unsigned size)
{
    /* Offsets start at the first byte of the respective object's body. */
    enum { file_properties_bytes = 80, duration_offset = 40, preroll_offset = 56,
           min_packet_offset = 68, max_packet_offset = 72 };
    enum { stream_prefix_bytes = 54, format_length_offset = 40, correction_length_offset = 44,
           stream_flags_offset = 48 };
    /* Offsets from the start of the wave format within the stream properties. */
    enum { wave_channels_offset = 2, wave_rate_offset = 4, wave_bytes_per_second_offset = 8,
           wave_block_offset = 12, wave_extra_length_offset = 16, wave_header_bytes = 18,
           wave_min_bytes = wave_header_bytes + music_settings_bytes };
    int file = 0, stream = 0;
    for (unsigned at = container_head; size - at >= object_head;) {
        const uint8_t *object = header + at, *body = object + object_head;
        unsigned long length = sound_le32(object + 16);
        if (sound_le32(object + 20) || length < object_head || length > size - at)
            break;
        length -= object_head;
        if (!memcmp(object, file_name, 16) && length >= file_properties_bytes) {
            m->packet_bytes = sound_le32(body + min_packet_offset);
            /* Subtract the ASF preroll, the milliseconds the header counts
               before playback, from the duration (100 ns units), then convert
               seconds to stereo pairs. The decoder handles the encoder's
               silent frames separately. */
            m->duration_pairs = (read_time(body + duration_offset) * 1e-7 -
                                 read_time(body + preroll_offset) * 1e-3) * music_rate;
            /* Leave room for the packet flags. Before field checks the end,
               next_packet can skip a correction flag byte and up to 15 data bytes. */
            file = m->packet_bytes > correction_prefix_max && m->packet_bytes <= packet_most &&
                   sound_le32(body + max_packet_offset) == m->packet_bytes;
        } else if (!memcmp(object, stream_name, 16) && length >= stream_prefix_bytes + wave_min_bytes &&
                   !memcmp(body, audio_name, 16) && !stream) {
            const uint8_t *wave = body + stream_prefix_bytes;
            unsigned long wave_bytes = sound_le32(body + format_length_offset);
            unsigned long spread = sound_le32(body + correction_length_offset);
            m->stream = sound_le16(body + stream_flags_offset) & stream_number_mask;
            m->form.channels = sound_le16(wave + wave_channels_offset);
            m->form.rate = sound_le32(wave + wave_rate_offset);
            m->form.bytes_a_second = sound_le32(wave + wave_bytes_per_second_offset);
            m->form.block = sound_le16(wave + wave_block_offset);
            memcpy(m->form.settings, wave + wave_header_bytes, sizeof(m->form.settings));
            stream = wave_bytes >= wave_min_bytes && wave_bytes <= length - stream_prefix_bytes &&
                     sound_le16(wave) == music_kind &&
                     sound_le16(wave + wave_extra_length_offset) >= music_settings_bytes &&
                     m->form.rate == music_rate && (m->form.channels == 1 || m->form.channels == 2) &&
                     m->form.block && m->form.bytes_a_second &&
                     /* SPREAD gives the byte count of the correction data
                        after the wave format. Its first byte gives the number
                        of packets over which the audio is spread. Reject
                        values above 1. block_part handles ordinary fragments
                        of a block that crosses a packet boundary. */
                     (!spread || (spread <= length - stream_prefix_bytes - wave_bytes && wave[wave_bytes] <= 1));
        }
        at += object_head + length;
    }
    return file && stream;
}

/* Identifies the container on the first read and opens the decoder if needed.
   Unrecognized input goes to read_plain. Once the ASF header is
   recognized, a bad header ends the piece instead. */
static void open_music(struct sound_music *m)
{
    uint8_t head[container_head];
    m->header_checked = 1;
    m->plain = 1;
    if (take(m, 0, head, 16) < 16 || memcmp(head, container_name, 16) || take(m, 0, head, sizeof(head)) < sizeof(head))
        return;
    m->plain = 0;
    m->ended = 1; /* until everything it needs is there */
    unsigned long size = sound_le32(head + 16);
    if (sound_le32(head + 20) || size < container_head || size > header_most)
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
    m->packet_data = malloc(m->packet_bytes);
    m->block = malloc(block_most);
    m->ended = !m->packet_data || !m->block;
    if (m->ended)
        return;
    int plays = sound_output_active(); /* if not, the time alone counts */
    if (plays)
        sound_music_prepare();
    if (plays && usable) {
        static int told;
        m->decoder = sound_music_host.open(&m->form);
        if (!m->decoder && !told++)
            fprintf(stderr, "sound: music: %s does not take the game's music, the music is silent. %s\n",
                    sound_music_host.name, sound_music_host.refused);
    }
    if (!m->decoder && m->duration_pairs >= 1 && m->duration_pairs < longest_quiet)
        m->quiet = (unsigned)m->duration_pairs;
}

static void add_silence(struct sound_music *m, unsigned pairs)
{
    int16_t (*room)[2] = sound_music_room(&m->sound, pairs);
    if (room) {
        memset(room, 0, pairs * sizeof(*room));
        m->sound.count += pairs;
    }
}

/* Decodes one block and appends its stereo pairs. If the decoder is
   missing or fails, discard any pairs it added for this block and
   append silence instead if space is available. Estimate the duration
   from the byte rate and limit the silence to silent_most pairs. */
static void whole_block(struct sound_music *m, const uint8_t *block, unsigned bytes)
{
    unsigned before = m->sound.count;
    if (m->decoder && sound_music_host.decode(m->decoder, block, bytes, &m->sound))
        return;
    m->sound.count = before;
    double pairs = (double)bytes * m->form.rate / m->form.bytes_a_second;
    add_silence(m, pairs < silent_most ? (unsigned)pairs : silent_most);
}

/* Assembles fragments of block NUMBER and sends each complete decoder
   block to whole_block. SIZE is the total size in bytes. AT is the
   fragment's byte offset. A fragment at offset zero starts a new block.
   Discard the block if a later fragment does not follow the previous one. */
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

struct cursor {
    const uint8_t *at, *end;
    int good;
};

/* Reads a little-endian integer and advances the cursor.
   The low two bits of WIDTH select 0, 1, 2 or 4 bytes.
   If the field runs past the end, clear c->good and return 0
   without advancing the cursor. */
static unsigned long field(struct cursor *c, unsigned width)
{
    unsigned bytes = (width & 3) == 3 ? 4 : width & 3;
    if ((unsigned)(c->end - c->at) < bytes) {
        c->good = 0;
        return 0;
    }
    unsigned long value = 0;
    for (unsigned i = 0; i < bytes; ++i)
        value |= (unsigned long)*c->at++ << (8 * i);
    return value;
}

/* Reads one payload and skips its data if it belongs to another stream.
   WIDTHS is the packet's byte with the widths of the payload's fields, two
   bits each as field takes them. From the lowest bits up they are for the
   extra header's length, the offset in the block and the block's number.
   Read the stream number as one byte regardless of the top two bits.
   EXTRA_HEADER_BYTES gives the length of the extra header. One of eight
   bytes or more begins with the size of the whole block. block_part refuses
   a block whose first payload comes without it. The later payloads need none,
   as the size is known by then. A header of one byte stands before small
   blocks packed together in one payload. They are not taken apart: the
   payload goes on without a size, as one with any other short header does.
   Only packets with several payloads give each length explicitly, using
   LENGTH_WIDTH. */
static void payload(struct sound_music *m, struct cursor *c, unsigned widths, int several, unsigned length_width)
{
    enum { min_block_header_bytes = 8 }; /* block size and presentation time */
    enum { block_number_shift = 4, block_offset_shift = 2, extra_length_shift = 0 };
    unsigned stream = (unsigned)field(c, 1) & stream_number_mask;
    unsigned number = (unsigned)field(c, widths >> block_number_shift);
    unsigned long at = field(c, widths >> block_offset_shift);
    unsigned long extra_header_bytes = field(c, widths >> extra_length_shift), size = 0;
    const uint8_t *extra_header = c->at;
    if (!c->good || extra_header_bytes > (unsigned long)(c->end - c->at)) {
        c->good = 0;
        return;
    }
    if (extra_header_bytes >= min_block_header_bytes)
        size = sound_le32(extra_header);
    c->at += extra_header_bytes;
    unsigned long bytes = several ? field(c, length_width) : (unsigned long)(c->end - c->at);
    if (!c->good || bytes > (unsigned long)(c->end - c->at)) {
        c->good = 0;
        return;
    }
    if (stream == m->stream && bytes)
        block_part(m, number, size, at, c->at, (unsigned)bytes);
    c->at += bytes;
}

/* Gets the next packet's sound or drains the decoder at the end.
   Without a decoder it uses the header's duration for silence when available.
   The blocks alone would give too long a time: the padding in the last one can make
   a short piece half as long again. */
static void next_packet(struct sound_music *m)
{
    if (m->quiet) {
        unsigned pairs = m->quiet < silent_most ? m->quiet : silent_most;
        add_silence(m, pairs);
        m->quiet -= pairs;
        m->ended = !m->quiet;
        return;
    }
    struct cursor c = {m->packet_data, m->packet_data + m->packet_bytes, 1};
    if (take(m, m->offset, m->packet_data, m->packet_bytes) < m->packet_bytes) {
        if (m->decoder)
            sound_music_host.decode(m->decoder, NULL, 0, &m->sound);
        m->ended = 1;
        return;
    }
    m->offset += m->packet_bytes;
    enum { multiple_payloads = 1, sequence_shift = 1, padding_shift = 3, packet_length_shift = 5 };
    if (*c.at & error_correction)
        c.at += 1 + (*c.at & correction_length_mask);
    unsigned packet_flags = (unsigned)field(&c, 1), widths = (unsigned)field(&c, 1);
    unsigned long length = field(&c, packet_flags >> packet_length_shift);
    field(&c, packet_flags >> sequence_shift);
    unsigned long padding = field(&c, packet_flags >> padding_shift);
    field(&c, 3); /* send time */
    field(&c, 2); /* duration */
    if (!c.good)
        return;
    /* a packet shorter than the packets' size is filled up after its end */
    unsigned long used = (unsigned long)(c.at - m->packet_data);
    unsigned long size = length && length < m->packet_bytes ? length : m->packet_bytes;
    if (size < used || padding > size - used)
        return;
    c.end = m->packet_data + size - padding;
    if (packet_flags & multiple_payloads) {
        /* The low six bits give the payload count. The high two select
           the width of each payload's length field. */
        enum { payload_count_mask = 0x3f, payload_length_shift = 6 };
        unsigned payload_flags = (unsigned)field(&c, 1);
        for (unsigned i = 0; i < (payload_flags & payload_count_mask) && c.good; ++i)
            payload(m, &c, widths, 1, payload_flags >> payload_length_shift);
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

/* Keeps unrecognized input moving as silence, one byte per input byte.
   Pads the first nonempty short read and stops. */
static unsigned read_plain(struct sound_music *m, BYTE *out, unsigned bytes)
{
    PORT_ADDRESS(void *) source = 0;
    DWORD got = read_once(m, m->offset, bytes, &source);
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
    if (!m->header_checked)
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
    free(m->packet_data);
    free(m->block);
    free(m);
}
