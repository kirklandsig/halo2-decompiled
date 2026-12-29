/* Decodes WMA blocks for music.c with Windows' wmadmod.dll.
   Start at load, which finds DllGetClassObject at run time and tests
   whether the factory can create a decoder. open_decoder sets the
   formats for one piece. decode sends blocks and collects samples.
   The port supplies the reference-counted buffers in bytes_object.
   Each COM object starts with its method table pointer and is the
   first argument to its methods. */
#ifdef _WIN32
#include "music.h"
#include <dlfcn.h>
#include <stdlib.h>
#include "../runtime/host_settings.h"

#include "com_windows.h"

static const struct component_id
    decoder_class = {0x2eeb4adf, 0x4578, 0x4d10, {0xbc, 0xa7, 0xbb, 0x95, 0x5f, 0x56, 0x32, 0x0a}},
    factory_kind = {0x00000001, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}},
    object_kind = {0x00000000, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}},
    decoder_kind = {0xd8ad0f58, 0x5494, 0x4102, {0x97, 0xc5, 0xec, 0x79, 0x8e, 0x59, 0xbc, 0xf4}},
    buffer_kind = {0x59eff8b9, 0x938c, 0x4a26, {0x82, 0xf2, 0x95, 0xcb, 0x84, 0xcd, 0xc8, 0x37}},
    audio_type = {0x73647561, 0x0000, 0x0010, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}},
    wave_shape_id = {0x05589f81, 0xc356, 0x11ce, {0xbf, 0x01, 0, 0xaa, 0, 0x55, 0x59, 0x5a}};

/* Describe either compressed WMA input or PCM output. The format tag
   goes in both minor.first and the wave record's kind field. */
struct media_type {
    struct component_id major, minor;
    int even_sizes, needs_others;
    unsigned long sample_bytes;
    struct component_id shape;
    void *owner;
    unsigned long format_bytes;
    unsigned char *format;
};
struct wave_shape {
    unsigned short kind, channels;
    unsigned long rate, bytes_a_second;
    unsigned short step, bits, more;
    unsigned char settings[music_settings_bytes];
};
enum { plain_wave_bytes = 18, plain_kind = 1 };

/* The calls' places in the tables: call_make in the factory's, the others in
   the decoder's. call_break tells the decoder that the input ends. */
enum { call_make = 3, call_input_type = 8, call_output_type = 9, call_break = 17,
       call_input = 21, call_output = 22 };

/* The port supplies input and output buffers with their own COM method
   table. The decoder can retain a buffer after the call returns.
   The last holder frees it. */
struct bytes_object;
struct bytes_calls {
    long(__stdcall *ask)(struct bytes_object *, const struct component_id *, void **);
    unsigned long(__stdcall *hold)(struct bytes_object *);
    unsigned long(__stdcall *let_go)(struct bytes_object *);
    long(__stdcall *set_length)(struct bytes_object *, unsigned long);
    long(__stdcall *room)(struct bytes_object *, unsigned long *);
    long(__stdcall *contents)(struct bytes_object *, unsigned char **, unsigned long *);
};
struct bytes_object {
    const struct bytes_calls *calls;
    long holders;
    unsigned long length, room;
    unsigned char bytes[];
};

static unsigned long __stdcall bytes_hold(struct bytes_object *b)
{
    return (unsigned long)__atomic_add_fetch(&b->holders, 1, __ATOMIC_SEQ_CST);
}

static unsigned long __stdcall bytes_let_go(struct bytes_object *b)
{
    long left = __atomic_sub_fetch(&b->holders, 1, __ATOMIC_SEQ_CST);
    if (!left)
        free(b);
    return (unsigned long)left;
}

static long __stdcall bytes_ask(struct bytes_object *b, const struct component_id *kind, void **out)
{
    *out = NULL;
    if (memcmp(kind, &object_kind, sizeof(*kind)) && memcmp(kind, &buffer_kind, sizeof(*kind)))
        return com_no_interface;
    bytes_hold(b);
    *out = b;
    return 0;
}

static long __stdcall bytes_set_length(struct bytes_object *b, unsigned long length)
{
    if (length > b->room)
        return com_invalid_argument;
    b->length = length;
    return 0;
}

static long __stdcall bytes_room(struct bytes_object *b, unsigned long *room)
{
    *room = b->room;
    return 0;
}

static long __stdcall bytes_contents(struct bytes_object *b, unsigned char **bytes, unsigned long *length)
{
    if (bytes)
        *bytes = b->bytes;
    if (length)
        *length = b->length;
    return 0;
}

static struct bytes_object *bytes_make(unsigned long room)
{
    static const struct bytes_calls table = {bytes_ask, bytes_hold, bytes_let_go, bytes_set_length, bytes_room,
                                             bytes_contents};
    struct bytes_object *b = malloc(sizeof(*b) + room);
    if (b) {
        b->calls = &table;
        b->holders = 1;
        b->length = 0;
        b->room = room;
    }
    return b;
}

typedef long(__stdcall *class_call)(const struct component_id *of, const struct component_id *kind, void **object);
typedef long(__stdcall *make_call)(void *self, void *outer, const struct component_id *kind, void **object);
typedef long(__stdcall *type_call)(void *self, unsigned long stream, const struct media_type *type,
                                   unsigned long flags);
typedef long(__stdcall *break_call)(void *self, unsigned long stream);
typedef long(__stdcall *input_call)(void *self, unsigned long stream, struct bytes_object *bytes,
                                    unsigned long flags, long long timestamp, long long duration);
struct output_buffer { struct bytes_object *bytes; unsigned long state; long long timestamp, duration; };
typedef long(__stdcall *output_call)(void *self, unsigned long flags, unsigned long count,
                                     struct output_buffer *places, unsigned long *state);
enum { block_whole = 1, more_output = 0x1000000 };

/* The library's DllGetClassObject, which load finds. The library is
   wmadmod.dll. HALO2_PORT_SOUND_MUSIC_LIBRARY names another file with the
   same call (the sound test's stand-in). The file stays loaded. */
static class_call find_class;

static void *try_decoder(void)
{
    void *factory = NULL, *decoder = NULL;
    if (find_class(&decoder_class, &factory_kind, &factory) >= 0 && factory) {
        if (((make_call)table_call(factory, call_make))(factory, NULL, &decoder_kind, &decoder) < 0)
            decoder = NULL;
        release(factory);
    }
    return decoder;
}

/* Creates a decoder or returns NULL. If the first attempt fails,
   initialize COM on this thread and try again if initialization succeeds.
   Wine's decoder needs COM on the thread that opens the piece.
   During a long draw that can be the sound clock's thread. */
static void *make_decoder(void)
{
    static void *components;
    void *decoder = try_decoder();
    if (decoder)
        return decoder;
    if (!components)
        components = dlopen("ole32.dll", RTLD_NOW);
    if (!components)
        return NULL;
    com_initialize_ex_call setup = (com_initialize_ex_call)dlsym(components, "CoInitializeEx");
    com_uninitialize_call undo = (com_uninitialize_call)dlsym(components, "CoUninitialize");
    if (!setup || !undo)
        return NULL;
    long result = setup(NULL, com_multithreaded);
    if (result < 0)
        return NULL;
    decoder = try_decoder();
    /* Keep the first COM setup for this thread's lifetime if the decoder
       opens. Undo the setup if creation fails or COM was already set up. */
    if (!decoder || result != 0)
        undo();
    return decoder;
}

static const char *load(void)
{
    const char *path = port_setting("HALO2_PORT_SOUND_MUSIC_LIBRARY");
    void *library = dlopen(path ? path : "wmadmod.dll", RTLD_NOW), *decoder;
    find_class = library ? (class_call)dlsym(library, "DllGetClassObject") : NULL;
    decoder = find_class ? make_decoder() : NULL;
    if (!decoder)
        return "Windows' own decoder for it (wmadmod.dll) is missing or does not start. On an N edition of Windows, "
               "add the Media Feature Pack in Settings, under Optional features, then restart the PC";
    release(decoder);
    return NULL;
}

/* Gives the decoder its input or output wave format and returns whether
   it accepts it. PLACE selects the method for that side. */
static int give_type(void *decoder, unsigned place, struct wave_shape *wave)
{
    struct media_type type = {.major = audio_type, .minor = audio_type, .even_sizes = 1, .shape = wave_shape_id};
    type.minor.first = wave->kind;
    type.sample_bytes = wave->step;
    type.format_bytes = plain_wave_bytes + wave->more;
    type.format = (unsigned char *)wave;
    return ((type_call)table_call(decoder, place))(decoder, 0, &type, 0) >= 0;
}

struct decoder { void *object; unsigned channels, room; };

/* Free the decoder record even if creation failed before it acquired a COM object. */
static void close_decoder(void *made)
{
    struct decoder *d = made;
    if (d->object)
        release(d->object);
    free(d);
}

/* Return a decoder for this piece, or NULL if creation or either format fails. */
static void *open_decoder(const struct sound_music_form *form)
{
    struct wave_shape in = {music_kind, (unsigned short)form->channels, form->rate, form->bytes_a_second,
                            (unsigned short)form->block, 16, music_settings_bytes, {0}};
    struct wave_shape out = {plain_kind, (unsigned short)form->channels, form->rate, form->rate * 2 * form->channels,
                             (unsigned short)(2 * form->channels), 16, 0, {0}};
    memcpy(in.settings, form->settings, sizeof(in.settings));
    struct decoder *d = calloc(1, sizeof(*d));
    if (!d)
        return NULL;
    d->object = make_decoder();
    d->channels = form->channels;
    d->room = out.bytes_a_second; /* a second at a time, more than a block holds */
    if (d->object && give_type(d->object, call_input_type, &in) && give_type(d->object, call_output_type, &out))
        return d;
    close_decoder(d);
    return NULL;
}

/* Submits one block, or signals the end of input when BYTES is NULL.
   A block can produce several output buffers. Append their samples as
   stereo pairs, repeating a mono channel on both sides.
   Return 1 when there are no pairs or the decoder requests no further
   output buffer. Return 0 if allocation, block submission or an output
   call fails. Pairs already appended stay in SOUND. */
static int decode(void *made, const uint8_t *bytes, unsigned count, struct sound_music_pairs *sound)
{
    struct decoder *d = made;
    if (bytes) {
        struct bytes_object *in = bytes_make(count);
        if (!in)
            return 0;
        memcpy(in->bytes, bytes, count);
        in->length = count;
        long taken = ((input_call)table_call(d->object, call_input))(d->object, 0, in, block_whole, 0, 0);
        bytes_let_go(in);
        if (taken < 0)
            return 0;
    } else {
        ((break_call)table_call(d->object, call_break))(d->object, 0);
    }
    for (;;) {
        unsigned long state = 0;
        struct output_buffer place = {bytes_make(d->room), 0, 0, 0};
        if (!place.bytes)
            return 0;
        long gave = ((output_call)table_call(d->object, call_output))(d->object, 0, 1, &place, &state);
        unsigned pairs = gave < 0 ? 0 : place.bytes->length / (2 * d->channels);
        int16_t (*room)[2] = sound_music_room(sound, pairs);
        const int16_t *from = (const int16_t *)place.bytes->bytes;
        for (unsigned i = 0; room && i < pairs; ++i, from += d->channels) {
            room[i][0] = from[0];
            room[i][1] = from[d->channels - 1];
        }
        sound->count += room ? pairs : 0;
        bytes_let_go(place.bytes);
        if (gave < 0 || !room)
            return 0;
        if (!pairs || !(place.state & more_output))
            return 1;
    }
}

const struct sound_music_host sound_music_host = {
    "Windows' own decoder (wmadmod.dll)",
    "Let Windows Update bring this Windows up to date, then restart the PC",
    load, open_decoder, decode, close_decoder};
#endif
