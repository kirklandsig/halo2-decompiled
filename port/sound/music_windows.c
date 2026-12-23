/* The game's music on Windows: the system's own decoder for it (the file
   wmadmod.dll, in every Windows since Vista but the N editions, sold
   without the media player, which can add it), loaded at run time. The
   file gives its decoder through one call by name, so nothing is set up
   on the game's thread and no list of components is asked. Its objects
   begin with a pointer to their table of calls, each call taking the
   object first; the places and the records are the public description's.
   Windows only. */
#ifdef _WIN32
#include "music.h"
#include <dlfcn.h>
#include <stdlib.h>

struct name_id { unsigned long first; unsigned short second, third; unsigned char rest[8]; };
static const struct name_id
    decoder_class = {0x2eeb4adf, 0x4578, 0x4d10, {0xbc, 0xa7, 0xbb, 0x95, 0x5f, 0x56, 0x32, 0x0a}},
    factory_kind = {0x00000001, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}},
    object_kind = {0x00000000, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}},
    decoder_kind = {0xd8ad0f58, 0x5494, 0x4102, {0x97, 0xc5, 0xec, 0x79, 0x8e, 0x59, 0xbc, 0xf4}},
    buffer_kind = {0x59eff8b9, 0x938c, 0x4a26, {0x82, 0xf2, 0x95, 0xcb, 0x84, 0xcd, 0xc8, 0x37}},
    audio_type = {0x73647561, 0x0000, 0x0010, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}},
    wave_shape = {0x05589f81, 0xc356, 0x11ce, {0xbf, 0x01, 0, 0xaa, 0, 0x55, 0x59, 0x5a}};

/* A kind of sound as the decoder takes it: the plain format's number in
   the name, and the format's record. */
struct media_type {
    struct name_id major, minor;
    int even_sizes, needs_others;
    unsigned long sample_bytes;
    struct name_id shape;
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

/* The calls' places in the tables. */
enum { call_release = 2, call_make = 3, call_input_type = 8, call_output_type = 9, call_break = 17,
       call_input = 21, call_output = 22 };

/* A block of bytes the decoder is given or fills: an object of the port's
   own with the decoder's table of calls. It ends with its last holder. */
struct bytes_object;
struct bytes_calls {
    long(__stdcall *ask)(struct bytes_object *, const struct name_id *, void **);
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
#define refused ((long)0x80004002)
#define bad_argument ((long)0x80070057)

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

static long __stdcall bytes_ask(struct bytes_object *b, const struct name_id *kind, void **out)
{
    *out = NULL;
    if (memcmp(kind, &object_kind, sizeof(*kind)) && memcmp(kind, &buffer_kind, sizeof(*kind)))
        return refused;
    bytes_hold(b);
    *out = b;
    return 0;
}

static long __stdcall bytes_set_length(struct bytes_object *b, unsigned long length)
{
    if (length > b->room)
        return bad_argument;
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

typedef long(__stdcall *class_call)(const struct name_id *of, const struct name_id *kind, void **object);
typedef unsigned long(__stdcall *release_call)(void *self);
typedef long(__stdcall *make_call)(void *self, void *outer, const struct name_id *kind, void **object);
typedef long(__stdcall *type_call)(void *self, unsigned long stream, const struct media_type *type,
                                   unsigned long flags);
typedef long(__stdcall *break_call)(void *self, unsigned long stream);
typedef long(__stdcall *input_call)(void *self, unsigned long stream, struct bytes_object *bytes,
                                    unsigned long flags, long long at, long long lasts);
struct output_place { struct bytes_object *bytes; unsigned long state; long long at, lasts; };
typedef long(__stdcall *output_call)(void *self, unsigned long flags, unsigned long count,
                                     struct output_place *places, unsigned long *state);
enum { block_whole = 1, more_waits = 0x1000000 };
typedef long(__stdcall *setup_call)(void *reserved, unsigned long kind);
typedef void(__stdcall *undo_call)(void);

static void *table_call(void *object, unsigned place)
{
    return (*(void ***)object)[place];
}

static void release(void *object)
{
    ((release_call)table_call(object, call_release))(object);
}

/* HALO2_PORT_SOUND_MUSIC_LIBRARY names another file with the same call
   (the sound test's stand-in). The file stays loaded. */
static class_call find_class;

static void *make_decoder(void)
{
    void *factory = NULL, *decoder = NULL;
    if (find_class(&decoder_class, &factory_kind, &factory) >= 0 && factory) {
        if (((make_call)table_call(factory, call_make))(factory, NULL, &decoder_kind, &decoder) < 0)
            decoder = NULL;
        release(factory);
    }
    return decoder;
}

static const char *load(void)
{
    const char *path = getenv("HALO2_PORT_SOUND_MUSIC_LIBRARY");
    void *library = dlopen(path && *path ? path : "wmadmod.dll", RTLD_NOW), *decoder;
    find_class = library ? (class_call)dlsym(library, "DllGetClassObject") : NULL;
    decoder = find_class ? make_decoder() : NULL;
    if (find_class && !decoder) {
        /* Wine's file of that name makes its decoder through the component
           library, which has to be set up on the thread first */
        void *components = dlopen("ole32.dll", RTLD_NOW);
        setup_call setup = components ? (setup_call)dlsym(components, "CoInitializeEx") : NULL;
        undo_call undo = components ? (undo_call)dlsym(components, "CoUninitialize") : NULL;
        if (setup && undo && setup(NULL, 0) >= 0 && !(decoder = make_decoder()))
            undo();
    }
    if (!decoder)
        return "Windows' own decoder for it (wmadmod.dll) is missing or does not start. On an N edition of Windows, "
               "add the Media Feature Pack in Settings, under Optional features, then restart the PC";
    release(decoder);
    return NULL;
}

/* Tells the decoder one side's kind of sound: 1 when it takes it. */
static int give_type(void *decoder, unsigned place, struct wave_shape *wave)
{
    struct media_type type = {.major = audio_type, .minor = audio_type, .even_sizes = 1, .shape = wave_shape};
    type.minor.first = wave->kind;
    type.sample_bytes = wave->step;
    type.format_bytes = plain_wave_bytes + wave->more;
    type.format = (unsigned char *)wave;
    return ((type_call)table_call(decoder, place))(decoder, 0, &type, 0) >= 0;
}

struct decoder { void *object; unsigned channels, room; };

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
    if (d->object)
        release(d->object);
    free(d);
    return NULL;
}

static void close_decoder(void *made)
{
    struct decoder *d = made;
    release(d->object);
    free(d);
}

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
        struct output_place place = {bytes_make(d->room), 0, 0, 0};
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
        if (!pairs || !(place.state & more_waits))
            return 1;
    }
}

const struct sound_music_host sound_music_host = {"wmadmod.dll", load, open_decoder, decode, close_decoder};
#endif
