/* A stand-in for the host's music decoder, for test.py's "music" part: the
   calls music_linux.c finds in the system's decoding library or, built for
   Windows, the one call music_windows.c finds and the two objects behind
   it. It decodes nothing: a block's first four bytes are its number N and
   it stands for 2,048 pairs, pair K holding (2048 N + K) % 30000 + 1 on
   the left and the same below zero on the right. As a real decoder does,
   it gives a block's sound only when the next one comes, or at the end.
   A block whose fifth byte is 255 is refused.

   MUSIC_STAND_IN_RECORD names a file that gets a line for each decoder
   opened, with what it was told, and for each one closed;
   MUSIC_STAND_IN_ONLY (Linux) names the one file, by the end of its path,
   that has a decoder for the music: any other copy of the stand-in then
   has none, as some distributions build theirs; MUSIC_STAND_IN_KIND (Linux) the kind of samples it gives: 1 and 3 are
   16-bit and float with the channels together, 6 and 8 with them apart. */
#ifndef _WIN32
#define _GNU_SOURCE /* dladdr */
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { block_pairs = 2048, settings_bytes = 10 };

static FILE *record(void)
{
    const char *path = getenv("MUSIC_STAND_IN_RECORD");
    return path ? fopen(path, "ab") : NULL;
}

static void record_open(int channels, int rate, int bytes_a_second, int block, const uint8_t *settings)
{
    FILE *file = record();
    if (!file)
        return;
    fprintf(file, "open %d %d %d %d ", channels, rate, bytes_a_second, block);
    for (int i = 0; i < settings_bytes; ++i)
        fprintf(file, "%02x", settings[i]);
    fprintf(file, "\n");
    fclose(file);
}

static void record_close(void)
{
    FILE *file = record();
    if (!file)
        return;
    fprintf(file, "close\n");
    fclose(file);
}

static int value(unsigned number, unsigned pair, int channel)
{
    int sample = (int)((number * block_pairs + pair) % 30000) + 1;
    return channel ? -sample : sample;
}

static unsigned number_of(const uint8_t *block)
{
    return block[0] | block[1] << 8 | block[2] << 16 | (unsigned)block[3] << 24;
}

#ifndef _WIN32
#include <dlfcn.h>
#define EXPORT __attribute__((visibility("default")))
struct codec { const char *name, *full_name; int type, id; };
struct form { int type, id; uint32_t tag; uint8_t *settings; int settings_bytes; };
struct block { void *owner; int64_t shown, decoded; uint8_t *data; int size; };
struct sound { uint8_t *data[8]; int line[8]; uint8_t **planes; int width, height, samples, kind; };
struct context { int channels, rate, bits, block, ending, opened; uint8_t settings[settings_bytes]; long held, ready; };

static const struct codec codec = {"wmav2", "stand-in", 1, 86024};

EXPORT const struct codec *avcodec_find_decoder_by_name(const char *name)
{
    const char *only = getenv("MUSIC_STAND_IN_ONLY");
    Dl_info self;
    if (only && dladdr(&codec, &self)) {
        size_t all = strlen(self.dli_fname), end = strlen(only);
        if (all < end || strcmp(self.dli_fname + all - end, only))
            return NULL;
    }
    return strcmp(name, codec.name) ? NULL : &codec;
}

EXPORT void *avcodec_alloc_context3(const struct codec *of)
{
    struct context *c = calloc(1, sizeof(*c));
    c->held = c->ready = -1;
    return of == &codec ? c : NULL;
}

EXPORT void avcodec_free_context(struct context **c)
{
    if (*c && (*c)->opened)
        record_close();
    free(*c);
    *c = NULL;
}

EXPORT struct form *avcodec_parameters_alloc(void) { return calloc(1, 256); }
EXPORT void avcodec_parameters_free(struct form **f)
{
    free((*f)->settings);
    free(*f);
    *f = NULL;
}

EXPORT int avcodec_parameters_to_context(struct context *c, const struct form *f)
{
    if (f->type != codec.type || f->id != codec.id || f->tag != 0x161 || f->settings_bytes != settings_bytes)
        return -22;
    memcpy(c->settings, f->settings, settings_bytes);
    return 0;
}

EXPORT int av_opt_set_int(struct context *c, const char *name, int64_t number, int flags)
{
    int *to = !strcmp(name, "ar") ? &c->rate : !strcmp(name, "b") ? &c->bits : !strcmp(name, "block_align") ? &c->block :
              !strcmp(name, "ac") ? &c->channels : NULL;
    if (!to || flags)
        return -1;
    *to = (int)number;
    return 0;
}

EXPORT int av_opt_set(struct context *c, const char *name, const char *text, int flags)
{
    if (strcmp(name, "ch_layout") || flags || getenv("MUSIC_STAND_IN_OLDER"))
        return -1; /* the older versions have no such setting: their channels are a number */
    c->channels = !strcmp(text, "stereo") ? 2 : 1;
    return 0;
}

EXPORT int avcodec_open2(struct context *c, const struct codec *of, void **more)
{
    (void)of, (void)more;
    if (getenv("MUSIC_STAND_IN_REFUSE"))
        return -1;
    record_open(c->channels, c->rate, c->bits / 8, c->block, c->settings);
    c->opened = 1;
    return 0;
}

EXPORT struct block *av_packet_alloc(void) { return calloc(1, 256); }
EXPORT void av_packet_unref(struct block *b)
{
    free(b->data);
    b->data = NULL;
    b->size = 0;
}
EXPORT void av_packet_free(struct block **b)
{
    av_packet_unref(*b);
    free(*b);
    *b = NULL;
}
EXPORT int av_new_packet(struct block *b, int size)
{
    b->data = calloc(1, (size_t)size + 64);
    b->size = size;
    return b->data ? 0 : -12;
}

EXPORT int avcodec_send_packet(struct context *c, const struct block *b)
{
    if (b && (b->size != c->block || b->data[4] == 255))
        return -1;
    c->ready = c->held;
    c->held = b ? (long)number_of(b->data) : -1;
    return 0;
}

EXPORT struct sound *av_frame_alloc(void) { return calloc(1, 1024); }
static void empty(struct sound *s)
{
    free(s->data[0]);
    free(s->data[1]);
    s->data[0] = s->data[1] = NULL;
}
EXPORT void av_frame_free(struct sound **s)
{
    empty(*s);
    free(*s);
    *s = NULL;
}

EXPORT int avcodec_receive_frame(struct context *c, struct sound *s)
{
    const char *kind = getenv("MUSIC_STAND_IN_KIND");
    empty(s);
    if (c->ready < 0)
        return -11;
    s->kind = kind ? atoi(kind) : 8;
    s->samples = block_pairs;
    int apart = s->kind > 4, floats = s->kind == 3 || s->kind == 8;
    for (int channel = 0; channel < c->channels; ++channel) {
        uint8_t **data = &s->data[apart ? channel : 0];
        if (!*data)
            *data = calloc(block_pairs * 2, sizeof(float));
        for (unsigned k = 0; k < block_pairs; ++k) {
            unsigned at = apart ? k : k * (unsigned)c->channels + (unsigned)channel;
            int sample = value((unsigned)c->ready, k, channel);
            if (floats)
                ((float *)*data)[at] = (float)sample / 32768;
            else
                ((int16_t *)*data)[at] = (int16_t)sample;
        }
    }
    c->ready = -1;
    return 0;
}

EXPORT void *av_mallocz(size_t size) { return calloc(1, size); }
EXPORT void av_log_set_level(int level) { (void)level; }

#else
/* The Windows side: a class object, then the decoder, each a pointer to a
   table of calls first. Places no one calls hold nothing. */
struct object { void *const *calls; long holders; };
struct media_type { unsigned char major[16], minor[16]; int even, others; unsigned long sample; unsigned char shape[16];
                    void *owner; unsigned long bytes; unsigned char *format; };
struct place { struct object *bytes; unsigned long state; long long at, lasts; };
struct decoder { struct object object; int channels, block, given, half; long held, ready; };
typedef long(__stdcall *contents_call)(void *, unsigned char **, unsigned long *);
typedef long(__stdcall *length_call)(void *, unsigned long);
typedef unsigned long(__stdcall *hold_call)(void *);

static unsigned long __stdcall let_go(struct object *o)
{
    if (--o->holders)
        return (unsigned long)o->holders;
    if (((struct decoder *)o)->given)
        record_close();
    free(o);
    return 0;
}

static unsigned word(const unsigned char *p, int bytes)
{
    unsigned number = 0;
    while (bytes--)
        number = number << 8 | p[bytes];
    return number;
}

static long __stdcall input_type(struct decoder *d, unsigned long stream, const struct media_type *t, unsigned long flags)
{
    const unsigned char *f = t->format;
    if (getenv("MUSIC_STAND_IN_REFUSE") || stream || flags || word(t->minor, 2) != 0x161 || word(f, 2) != 0x161 ||
        t->bytes != 28 || word(f + 16, 2) != settings_bytes)
        return (long)0x80040205;
    d->channels = (int)word(f + 2, 2);
    d->block = (int)word(f + 12, 2);
    record_open(d->channels, (int)word(f + 4, 4), (int)word(f + 8, 4), d->block, f + 18);
    d->given = 1;
    return 0;
}

static long __stdcall output_type(struct decoder *d, unsigned long stream, const struct media_type *t, unsigned long flags)
{
    const unsigned char *f = t->format;
    int step = 2 * d->channels;
    return stream || flags || !d->given || word(t->minor, 2) != 1 || word(f, 2) != 1 || (int)word(f + 2, 2) != d->channels ||
           (int)word(f + 12, 2) != step || word(f + 8, 4) != word(f + 4, 4) * (unsigned)step ? (long)0x80040205 : 0;
}

static long __stdcall ending(struct decoder *d, unsigned long stream)
{
    (void)stream;
    d->ready = d->held;
    d->held = -1;
    return 0;
}

static long __stdcall input(struct decoder *d, unsigned long stream, struct object *bytes, unsigned long flags,
                            long long at, long long lasts)
{
    unsigned char *data;
    unsigned long length;
    (void)at, (void)lasts;
    /* held and let go, as the real one may keep it a while */
    ((hold_call)bytes->calls[1])(bytes);
    ((contents_call)bytes->calls[5])(bytes, &data, &length);
    int good = !stream && flags == 1 && (int)length == d->block && data[4] != 255;
    if (good) {
        d->ready = d->held;
        d->held = (long)number_of(data);
    }
    ((hold_call)bytes->calls[2])(bytes);
    return good ? 0 : (long)0x80004005;
}

/* Half a block's sound at a time, so the caller has to ask again. */
static long __stdcall output(struct decoder *d, unsigned long flags, unsigned long count, struct place *place,
                             unsigned long *state)
{
    unsigned char *data;
    unsigned long room, pairs = block_pairs / 2;
    if (flags || count != 1)
        return (long)0x80070057;
    *state = 0;
    ((length_call)place->bytes->calls[4])(place->bytes, (unsigned long)&room);
    ((contents_call)place->bytes->calls[5])(place->bytes, &data, NULL);
    if (d->ready < 0 || room < pairs * 2 * (unsigned long)d->channels) {
        ((length_call)place->bytes->calls[3])(place->bytes, 0);
        return 1;
    }
    for (unsigned k = 0; k < pairs; ++k)
        for (int channel = 0; channel < d->channels; ++channel)
            ((short *)data)[k * (unsigned)d->channels + (unsigned)channel] =
                (short)value((unsigned)d->ready, k + (d->half ? pairs : 0), channel);
    ((length_call)place->bytes->calls[3])(place->bytes, pairs * 2 * (unsigned long)d->channels);
    if (d->half)
        d->ready = -1;
    else
        place->state = 0x1000000;
    d->half = !d->half;
    return 0;
}

static void *const decoder_calls[24] = {[2] = let_go, [8] = input_type, [9] = output_type, [17] = ending, [21] = input,
                                        [22] = output};

static long __stdcall make(struct object *factory, void *outer, const unsigned char *kind, void **out)
{
    struct decoder *d = calloc(1, sizeof(*d));
    (void)factory;
    *out = NULL;
    if (!d || outer || word(kind, 4) != 0xd8ad0f58)
        return (long)0x80004002;
    d->object.calls = decoder_calls;
    d->object.holders = 1;
    d->held = d->ready = -1;
    *out = d;
    return 0;
}

static void *const factory_calls[5] = {[2] = let_go, [3] = make};

long __stdcall stand_in_class(const unsigned char *of, const unsigned char *kind, void **out)
{
    struct decoder *factory = calloc(1, sizeof(*factory)); /* as large, so let_go reads its own bytes */
    *out = NULL;
    if (!factory || word(of, 4) != 0x2eeb4adf || word(kind, 4) != 1)
        return (long)0x80040111;
    factory->object.calls = factory_calls;
    factory->object.holders = 1;
    *out = factory;
    return 0;
}
#endif
