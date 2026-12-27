/* Stands in for Windows' WMA decoder in the music tests. Exports
   DllGetClassObject and supplies the factory and decoder that music_windows.c
   expects. music_test_decoder.h describes the samples generated here. */
#include "music_test_decoder.h"
#include "com_windows.h"
#include <dlfcn.h>

enum { wma_tag = 0x161, pcm_tag = 1, wave_header_bytes = 18 };
enum { block_whole = 1, more_output = 0x1000000 };

/* The stand-in checks the first word of each identifier supplied by music_windows.c. */
static const uint32_t decoder_interface_word = 0xd8ad0f58, decoder_class_word = 0x2eeb4adf;
static const uint32_t factory_interface_word = 1;
#define media_type_rejected ((long)0x80040205)
#define class_unavailable ((long)0x80040111)

/* The Windows side: a class object, then the decoder, each a pointer to a
   table of calls first. Places no one calls hold nothing. */
struct object { void *const *calls; long holders; };
struct media_type {
    unsigned char major[16], minor[16];
    int even_sizes, needs_others;
    unsigned long sample_bytes;
    unsigned char shape[16];
    void *owner;
    unsigned long format_bytes;
    unsigned char *format;
};
struct output_buffer { struct object *bytes; unsigned long state; long long timestamp, duration; };

/* Each accepted block makes the previous one ready for output.
   HELD and READY are block numbers, with -1 for an empty slot. */
struct decoder {
    struct object object;
    int channels, block, input_type_accepted, half;
    long held, ready;
};
typedef long(__stdcall *contents_call)(void *, unsigned char **, unsigned long *);
typedef long(__stdcall *length_call)(void *, unsigned long);
typedef long(__stdcall *capacity_call)(void *, unsigned long *);
typedef unsigned long(__stdcall *hold_call)(void *);

static unsigned long __stdcall let_go(struct object *o)
{
    if (--o->holders)
        return (unsigned long)o->holders;
    if (((struct decoder *)o)->input_type_accepted)
        record_close();
    free(o);
    return 0;
}

static long __stdcall input_type(struct decoder *d, unsigned long stream,
                                 const struct media_type *t, unsigned long flags)
{
    const unsigned char *f = t->format;
    if (getenv("MUSIC_STAND_IN_REFUSE") || stream || flags ||
        sound_le16(t->minor) != wma_tag || sound_le16(f) != wma_tag ||
        t->format_bytes != wave_header_bytes + settings_bytes || sound_le16(f + 16) != settings_bytes)
        return media_type_rejected;
    d->channels = (int)sound_le16(f + 2);
    d->block = (int)sound_le16(f + 12);
    record_open(d->channels, (int)sound_le32(f + 4), (int)sound_le32(f + 8), d->block, f + wave_header_bytes);
    d->input_type_accepted = 1;
    return 0;
}

static long __stdcall output_type(struct decoder *d, unsigned long stream,
                                  const struct media_type *t, unsigned long flags)
{
    const unsigned char *f = t->format;
    int step = 2 * d->channels;
    return stream || flags || !d->input_type_accepted ||
           sound_le16(t->minor) != pcm_tag || sound_le16(f) != pcm_tag ||
           (int)sound_le16(f + 2) != d->channels || (int)sound_le16(f + 12) != step ||
           sound_le32(f + 8) != sound_le32(f + 4) * (unsigned)step
               ? media_type_rejected : 0;
}

static long __stdcall ending(struct decoder *d, unsigned long stream)
{
    (void)stream;
    d->ready = d->held;
    d->held = -1;
    return 0;
}

static long __stdcall input(struct decoder *d, unsigned long stream, struct object *bytes, unsigned long flags,
                            long long timestamp, long long duration)
{
    unsigned char *data;
    unsigned long length;
    (void)timestamp, (void)duration;
    /* held and let go, as the real one may keep it a while */
    ((hold_call)bytes->calls[1])(bytes);
    ((contents_call)bytes->calls[5])(bytes, &data, &length);
    int good = !stream && flags == block_whole && (int)length == d->block && data[4] != 255;
    if (good) {
        d->ready = d->held;
        d->held = (long)sound_le32(data);
    }
    ((hold_call)bytes->calls[2])(bytes);
    return good ? 0 : com_failed;
}

/* Writes half a block of samples and returns 0. The first half sets
   more_output so the caller has to ask again. Returns 1 with zero
   bytes written if no block is ready or the buffer is too small.
   Nonzero flags or a buffer count other than one give an error. */
static long __stdcall output(struct decoder *d, unsigned long flags, unsigned long count, struct output_buffer *buffer,
                             unsigned long *state)
{
    unsigned char *data;
    unsigned long room, pairs = block_pairs / 2;
    if (flags || count != 1)
        return com_invalid_argument;
    *state = 0;
    /* Slot 4 writes the capacity through a pointer. Slot 3 below takes
       the number of bytes written by value (music_windows.c, bytes_calls). */
    ((capacity_call)buffer->bytes->calls[4])(buffer->bytes, &room);
    ((contents_call)buffer->bytes->calls[5])(buffer->bytes, &data, NULL);
    if (d->ready < 0 || room < pairs * 2 * (unsigned long)d->channels) {
        ((length_call)buffer->bytes->calls[3])(buffer->bytes, 0);
        return 1;
    }
    for (unsigned k = 0; k < pairs; ++k)
        for (int channel = 0; channel < d->channels; ++channel)
            ((short *)data)[k * (unsigned)d->channels + (unsigned)channel] =
                (short)value((unsigned)d->ready, k + (d->half ? pairs : 0), channel);
    ((length_call)buffer->bytes->calls[3])(buffer->bytes, pairs * 2 * (unsigned long)d->channels);
    if (d->half)
        d->ready = -1;
    else
        buffer->state = more_output;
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
    if (!d || outer || sound_le32(kind) != decoder_interface_word) {
        free(d);
        return com_no_interface;
    }
    d->object.calls = decoder_calls;
    d->object.holders = 1;
    d->held = d->ready = -1;
    *out = d;
    return 0;
}

static void *const factory_calls[5] = {[2] = let_go, [3] = make};

/* Returns true if the calling thread already has COM initialized in
   the requested mode. Wine's decoder requires COM on this thread.
   A second setup returns 1. Undo our own setup whenever it succeeds. */
static int thread_ready(void)
{
    void *library = dlopen("ole32.dll", RTLD_NOW);
    if (!library)
        return 0;
    com_initialize_ex_call setup = dlsym(library, "CoInitializeEx");
    com_uninitialize_call undo = dlsym(library, "CoUninitialize");
    long result = setup && undo ? setup(NULL, com_multithreaded) : -1;
    if (result >= 0)
        undo();
    dlclose(library);
    return result == 1;
}

long __stdcall stand_in_class(const unsigned char *of, const unsigned char *kind, void **out)
{
    if (getenv("MUSIC_TEST_OTHER_THREAD") && !thread_ready())
        return -1;
    /* The factory shares let_go with the decoder. Allocate the full
       record so let_go can read input_type_accepted, which stays zero for a factory. */
    struct decoder *factory = calloc(1, sizeof(*factory));
    *out = NULL;
    if (!factory || sound_le32(of) != decoder_class_word || sound_le32(kind) != factory_interface_word) {
        free(factory);
        return class_unavailable;
    }
    factory->object.calls = factory_calls;
    factory->object.holders = 1;
    *out = factory;
    return 0;
}
