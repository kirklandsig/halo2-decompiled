/* The game's music on Linux and Android: libavcodec, loaded at run
   time. Its calls are found by name. Of its records only the first
   fields are read, which have kept their places in every version named
   here; everything after them is set by the library's own setting names. */
#ifndef _WIN32
#include "music.h"
#include <dlfcn.h>
#include <stdlib.h>
#include "../runtime/host_settings.h"

/* What the library's records begin with, by its public description. */
struct library_codec { const char *name, *full_name; int type, id; };
struct library_form { int type, id; uint32_t tag; uint8_t *settings; int settings_bytes; };
struct library_block { void *owner; int64_t shown, decoded; uint8_t *data; int size; };
struct library_sound { uint8_t *data[8]; int line[8]; uint8_t **planes; int width, height, samples, kind; };
/* The sample kinds: 16-bit or float, the channels together or apart. */
enum { kind_words = 1, kind_floats = 3, kind_words_apart = 6, kind_floats_apart = 8 };
/* The room the library wants after a buffer it reads. */
enum { library_margin = 64 };

static struct {
    const struct library_codec *(*find)(const char *);
    void *(*make)(const struct library_codec *);
    void (*unmake)(void **);
    struct library_form *(*form_make)(void);
    void (*form_unmake)(struct library_form **);
    int (*form_give)(void *, const struct library_form *);
    int (*open)(void *, const struct library_codec *, void **);
    struct library_block *(*block_make)(void);
    void (*block_unmake)(struct library_block **);
    int (*block_room)(struct library_block *, int);
    void (*block_empty)(struct library_block *);
    int (*send)(void *, const struct library_block *);
    int (*receive)(void *, struct library_sound *);
    struct library_sound *(*sound_make)(void);
    void (*sound_unmake)(struct library_sound **);
    void *(*memory)(size_t);
    int (*set_number)(void *, const char *, int64_t, int);
    int (*set_text)(void *, const char *, const char *, int);
    void (*messages)(int);
} library;

static const struct { void *call; const char *name; } calls[] = {
    {&library.find, "avcodec_find_decoder_by_name"}, {&library.make, "avcodec_alloc_context3"},
    {&library.unmake, "avcodec_free_context"}, {&library.form_make, "avcodec_parameters_alloc"},
    {&library.form_unmake, "avcodec_parameters_free"}, {&library.form_give, "avcodec_parameters_to_context"},
    {&library.open, "avcodec_open2"}, {&library.block_make, "av_packet_alloc"},
    {&library.block_unmake, "av_packet_free"}, {&library.block_room, "av_new_packet"},
    {&library.block_empty, "av_packet_unref"}, {&library.send, "avcodec_send_packet"},
    {&library.receive, "avcodec_receive_frame"}, {&library.sound_make, "av_frame_alloc"},
    {&library.sound_unmake, "av_frame_free"}, {&library.memory, "av_mallocz"},
    {&library.set_number, "av_opt_set_int"}, {&library.set_text, "av_opt_set"},
    {&library.messages, "av_log_set_level"},
};

/* 1 when LOADED has the calls and a decoder for the game's music. */
static int usable(void *loaded)
{
    for (unsigned i = 0; i < sizeof(calls) / sizeof(calls[0]); ++i) {
        void *found = dlsym(loaded, calls[i].name);
        if (!found)
            return 0;
        memcpy(calls[i].call, &found, sizeof(found));
    }
    library.messages(-8); /* none of its own lines */
    return library.find("wmav2") != NULL;
}

/* The versions whose records begin as above, the newest first (one
   distribution names version 58's file by its second number too). One
   that is there without a decoder for the music, as some distributions
   build it, leaves the choice to the next.
   HALO2_PORT_SOUND_MUSIC_LIBRARY names another library with the same
   calls (the sound test's stand-in). README.md, "The game's music", has
   where the packages' names come from. */
static const char *load(void)
{
#ifdef __ANDROID__
    static const char *const names[] = {"libavcodec.so"};
    const char *path = NULL;
#else
    static const char *const names[] = {"libavcodec.so.63", "libavcodec.so.62", "libavcodec.so.61",
                                        "libavcodec.so.60", "libavcodec.so.59", "libavcodec.so.58",
                                        "libavcodec.so.58.134"};
    const char *path = port_setting("HALO2_PORT_SOUND_MUSIC_LIBRARY");
#endif
    const char *const *name = path ? &path : names;
    int found = 0;
    for (unsigned left = name == names ? sizeof(names) / sizeof(names[0]) : 1; left; --left, ++name) {
        void *loaded = dlopen(*name, RTLD_NOW | RTLD_LOCAL);
        if (loaded && usable(loaded))
            return NULL;
        if (loaded)
            dlclose(loaded);
        found |= loaded != NULL;
    }
#ifdef __ANDROID__
    return found ? "no suitable decoder in libavcodec" : "no libavcodec in the app";
#else
    return found ? "the 32-bit libavcodec here cannot play it. On Fedora install libavcodec-freeworld.i686 "
                   "from RPM Fusion, elsewhere your system's full libavcodec, the 32-bit one"
                 : "the 32-bit libavcodec is not installed. Install libavcodec60:i386 on Ubuntu 24.04 and Mint 22 "
                   "(another number on other releases and on Debian), libavcodec-free.i686 on Fedora, "
                   "libavcodec62-32bit on openSUSE, lib32-ffmpeg from the AUR on Arch";
#endif
}

struct decoder { void *library; struct library_block *block; struct library_sound *sound; unsigned channels; };

static void close_decoder(void *made)
{
    struct decoder *d = made;
    if (d->library)
        library.unmake(&d->library);
    if (d->block)
        library.block_unmake(&d->block);
    if (d->sound)
        library.sound_unmake(&d->sound);
    free(d);
}

static void *open_decoder(const struct sound_music_form *form)
{
    const struct library_codec *codec = library.find("wmav2");
    struct library_form *given = library.form_make();
    struct decoder *d = calloc(1, sizeof(*d));
    int good = 0;
    if (d && given && (given->settings = library.memory(sizeof(form->settings) + library_margin)) != NULL) {
        given->type = codec->type;
        given->id = codec->id;
        given->tag = music_kind;
        memcpy(given->settings, form->settings, sizeof(form->settings));
        given->settings_bytes = sizeof(form->settings);
        d->channels = form->channels;
        d->library = library.make(codec);
        d->block = library.block_make();
        d->sound = library.sound_make();
        good = d->library && d->block && d->sound && library.form_give(d->library, given) >= 0 &&
               library.set_number(d->library, "ar", form->rate, 0) >= 0 &&
               library.set_number(d->library, "b", form->bytes_a_second * 8, 0) >= 0 &&
               library.set_number(d->library, "block_align", form->block, 0) >= 0 &&
               /* the channels by name, or in the older versions by number */
               (library.set_text(d->library, "ch_layout", form->channels == 2 ? "stereo" : "mono", 0) >= 0 ||
                library.set_number(d->library, "ac", form->channels, 0) >= 0) &&
               library.open(d->library, codec, NULL) >= 0;
    }
    if (given)
        library.form_unmake(&given);
    if (d && !good) {
        close_decoder(d);
        d = NULL;
    }
    return d;
}

/* One channel's sample of the library's sound. */
static int16_t sample(const struct library_sound *sound, unsigned channels, unsigned channel, unsigned i)
{
    switch (sound->kind) {
    case kind_words: return ((const int16_t *)sound->data[0])[channels * i + channel];
    case kind_words_apart: return ((const int16_t *)sound->data[channel])[i];
    case kind_floats: return sound_music_sample(((const float *)sound->data[0])[channels * i + channel]);
    case kind_floats_apart: return sound_music_sample(((const float *)sound->data[channel])[i]);
    }
    return 0;
}

static int decode(void *made, const uint8_t *bytes, unsigned count, struct sound_music_pairs *sound)
{
    struct decoder *d = made;
    if (bytes) {
        if (library.block_room(d->block, (int)count) < 0)
            return 0;
        memcpy(d->block->data, bytes, count);
    }
    int sent = library.send(d->library, bytes ? d->block : NULL);
    if (bytes)
        library.block_empty(d->block);
    if (sent < 0)
        return 0;
    while (library.receive(d->library, d->sound) >= 0) {
        unsigned samples = d->sound->samples > 0 ? (unsigned)d->sound->samples : 0;
        int16_t (*room)[2] = sound_music_room(sound, samples);
        if (!room)
            return 0;
        for (unsigned i = 0; i < samples; ++i) {
            room[i][0] = sample(d->sound, d->channels, 0, i);
            room[i][1] = d->channels == 2 ? sample(d->sound, d->channels, 1, i) : room[i][0];
        }
        sound->count += samples;
    }
    return 1;
}

const struct sound_music_host sound_music_host = {
#ifdef __ANDROID__
    "the app's libavcodec",
#else
    "libavcodec, the 32-bit one",
#endif
    load, open_decoder, decode, close_decoder
};
#endif
