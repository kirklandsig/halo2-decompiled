/* Stands in for Windows' WMA decoder in the music tests. Start at
   stand_in_class, which the build exports as DllGetClassObject (test_build.py).
   It supplies the factory, and the factory makes the decoder that
   music_windows.c expects. music_test_decoder.h describes the samples
   generated here. */
#include "music_test_decoder.h"
#include "com_windows.h"
#include <dlfcn.h>

enum { wma_tag = 0x161, pcm_tag = 1, wave_header_bytes = 18 };
/* Where a wave header has its fields, in bytes from its beginning. */
enum { channels_at = 2, sample_rate_at = 4, bytes_per_second_at = 8, block_alignment_at = 12, extra_size_at = 16 };
enum { block_whole = 1, more_output = 0x1000000 };

/* The stand-in checks the first 32 bits of the class and interface identifiers supplied by music_windows.c. */
static const uint32_t decoder_interface_word = 0xd8ad0f58, decoder_class_word = 0x2eeb4adf;
static const uint32_t factory_interface_word = 1;
#define media_type_rejected ((long)0x80040205)
#define class_unavailable ((long)0x80040111)

/* What the factory, the decoder and music_windows.c's buffers begin with: a
   pointer to the table of their calls, then the count of their holders.
   Places in this file's tables that no one calls are NULL. */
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
   HELD and READY are block numbers, with -1 for an empty slot.
   HALF is set once the first half of READY's samples is out. */
struct decoder {
    struct object object;
    int channels, block, input_type_accepted, half;
    long held, ready;
};

/* Buffer method slots in music_windows.c's bytes_calls. */
enum { call_hold = 1, call_set_length = 3, call_capacity = 4, call_contents = 5 };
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
        t->format_bytes != wave_header_bytes + settings_bytes || sound_le16(f + extra_size_at) != settings_bytes)
        return media_type_rejected;
    d->channels = (int)sound_le16(f + channels_at);
    d->block = (int)sound_le16(f + block_alignment_at);
    record_open(d->channels, (int)sound_le32(f + sample_rate_at), (int)sound_le32(f + bytes_per_second_at),
                d->block, f + wave_header_bytes);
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
           (int)sound_le16(f + channels_at) != d->channels || (int)sound_le16(f + block_alignment_at) != step ||
           sound_le32(f + bytes_per_second_at) != sound_le32(f + sample_rate_at) * (unsigned)step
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
    ((hold_call)bytes->calls[call_hold])(bytes);
    ((contents_call)bytes->calls[call_contents])(bytes, &data, &length);
    int good = !stream && flags == block_whole && (int)length == d->block && data[4] != 255;
    if (good) {
        d->ready = d->held;
        d->held = (long)sound_le32(data);
    }
    release(bytes);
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
    /* Capacity is returned through a pointer. Set length takes the byte count by value. */
    ((capacity_call)buffer->bytes->calls[call_capacity])(buffer->bytes, &room);
    ((contents_call)buffer->bytes->calls[call_contents])(buffer->bytes, &data, NULL);
    const unsigned long bytes = pairs * sizeof(short) * (unsigned long)d->channels;
    if (d->ready < 0 || room < bytes) {
        ((length_call)buffer->bytes->calls[call_set_length])(buffer->bytes, 0);
        return 1;
    }
    for (unsigned k = 0; k < pairs; ++k)
        for (int channel = 0; channel < d->channels; ++channel)
            ((short *)data)[k * (unsigned)d->channels + (unsigned)channel] =
                (short)known_sample((unsigned)d->ready, k + (d->half ? pairs : 0), channel);
    ((length_call)buffer->bytes->calls[call_set_length])(buffer->bytes, bytes);
    if (d->half)
        d->ready = -1;
    else
        buffer->state = more_output;
    d->half = !d->half;
    return 0;
}

/* Keep the Windows slots independent of music_windows.c so a call in the wrong slot fails the test. */
enum { call_make = 3, factory_call_count = 5 };
enum { call_input_type = 8, call_output_type = 9, call_break = 17, call_input = 21, call_output = 22,
       decoder_call_count = 24 };

static void *const decoder_calls[decoder_call_count] = {
    [call_release] = let_go, [call_input_type] = input_type, [call_output_type] = output_type,
    [call_break] = ending, [call_input] = input, [call_output] = output
};

static long __stdcall create_test_decoder(struct object *factory, void *outer, const unsigned char *interface_id,
                                          void **out)
{
    struct decoder *d = calloc(1, sizeof(*d));
    (void)factory;
    *out = NULL;
    if (!d || outer || sound_le32(interface_id) != decoder_interface_word) {
        free(d);
        return com_no_interface;
    }
    d->object.calls = decoder_calls;
    d->object.holders = 1;
    d->held = d->ready = -1;
    *out = d;
    return 0;
}

static void *const factory_calls[factory_call_count] = {
    [call_release] = let_go, [call_make] = create_test_decoder
};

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

long __stdcall stand_in_class(const unsigned char *class_id, const unsigned char *interface_id, void **out)
{
    if (getenv("MUSIC_TEST_OTHER_THREAD") && !thread_ready())
        return -1;
    /* The factory shares let_go with the decoder. Allocate the full
       record so let_go can read input_type_accepted, which stays zero for a factory. */
    struct decoder *factory = calloc(1, sizeof(*factory));
    *out = NULL;
    if (!factory || sound_le32(class_id) != decoder_class_word || sound_le32(interface_id) != factory_interface_word) {
        free(factory);
        return class_unavailable;
    }
    factory->object.calls = factory_calls;
    factory->object.holders = 1;
    *out = factory;
    return 0;
}
