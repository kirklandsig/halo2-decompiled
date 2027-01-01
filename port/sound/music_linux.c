/* Decodes WMA blocks for music.c with libavcodec on Linux, Android and the Mac.
   Loads calls and sets options by name at run time, using only fields whose offsets agree across versions.
   The Mac build translates library names in port/macos/sound/music_names.h.
   Start at sound_music_host at the end, the calls that music.c makes. */
#ifndef _WIN32
#include "music.h"
#include "library_calls.h"
#include <errno.h>
#include <stdlib.h>
#include "../runtime/host_settings.h"

/* What the library's records begin with, by its public description. */
struct av_codec { const char *name, *long_name; int type, id; };
struct av_parameters { int type, id; uint32_t tag; uint8_t *extradata; int extradata_size; };
struct av_packet { void *buf; int64_t pts, dts; uint8_t *data; int size; };
struct av_frame { uint8_t *data[8]; int linesize[8]; uint8_t **extended_data; int width, height, nb_samples, format; };
/* The sample formats: 16-bit or float, the channels together or apart. */
enum { format_s16 = 1, format_float = 3, format_s16_planar = 6, format_float_planar = 8 };
/* Bytes of zero padding the library requires after the input data. */
enum { buffer_padding = 64 };
/* One WMA frame at 44,100 Hz, regardless of how the library groups its output. */
enum { frame_pairs = 2048 };
/* In the fifth byte of the music's settings: a frame may begin in one block and end in the next. */
enum { settings_options = 4, option_frames_cross_blocks = 2 };

static struct {
    const struct av_codec *(*find_decoder_by_name)(const char *);
    void *(*alloc_context)(const struct av_codec *);
    void (*free_context)(void **);
    struct av_parameters *(*parameters_alloc)(void);
    void (*parameters_free)(struct av_parameters **);
    int (*parameters_to_context)(void *, const struct av_parameters *);
    int (*open)(void *, const struct av_codec *, void **);
    struct av_packet *(*packet_alloc)(void);
    void (*packet_free)(struct av_packet **);
    int (*new_packet)(struct av_packet *, int);
    void (*packet_unref)(struct av_packet *);
    int (*send_packet)(void *, const struct av_packet *);
    int (*receive_frame)(void *, struct av_frame *);
    struct av_frame *(*frame_alloc)(void);
    void (*frame_free)(struct av_frame **);
    void *(*mallocz)(size_t);
    int (*opt_set_int)(void *, const char *, int64_t, int);
    int (*opt_set)(void *, const char *, const char *, int);
    void (*log_set_level)(int);
} library;

static const struct sound_library_call calls[] = {
    {&library.find_decoder_by_name, "avcodec_find_decoder_by_name"}, {&library.alloc_context, "avcodec_alloc_context3"},
    {&library.free_context, "avcodec_free_context"}, {&library.parameters_alloc, "avcodec_parameters_alloc"},
    {&library.parameters_free, "avcodec_parameters_free"},
    {&library.parameters_to_context, "avcodec_parameters_to_context"},
    {&library.open, "avcodec_open2"}, {&library.packet_alloc, "av_packet_alloc"},
    {&library.packet_free, "av_packet_free"}, {&library.new_packet, "av_new_packet"},
    {&library.packet_unref, "av_packet_unref"}, {&library.send_packet, "avcodec_send_packet"},
    {&library.receive_frame, "avcodec_receive_frame"}, {&library.frame_alloc, "av_frame_alloc"},
    {&library.frame_free, "av_frame_free"}, {&library.mallocz, "av_mallocz"},
    {&library.opt_set_int, "av_opt_set_int"}, {&library.opt_set, "av_opt_set"},
    {&library.log_set_level, "av_log_set_level"},
};

/* Fills LIBRARY with the calls that it finds in LOADED. Returns 1 if LOADED has them all and a decoder for the
   game's music, 0 otherwise. */
static int usable(void *loaded)
{
    if (!sound_load_calls(loaded, calls, sizeof(calls) / sizeof(calls[0])))
        return 0;
    library.log_set_level(-8); /* none of its own lines */
    return library.find_decoder_by_name("wmav2") != NULL;
}

#ifdef __ANDROID__
static const char *const library_names[] = {"libavcodec.so"};
static const char *library_path(void) { return NULL; }
static const char *load_error(int found)
{
    return found ? "no suitable decoder in libavcodec" : "no libavcodec in the app";
}
#else
static const char *const library_names[] = {"libavcodec.so.63", "libavcodec.so.62", "libavcodec.so.61",
                                            "libavcodec.so.60", "libavcodec.so.59", "libavcodec.so.58",
                                            "libavcodec.so.58.134"};
static const char *library_path(void) { return port_setting("HALO2_PORT_SOUND_MUSIC_LIBRARY"); }

#ifdef __APPLE__
static const char *load_error(int found)
{
    return found ? "the libavcodec here cannot play it. Install Homebrew's: brew install ffmpeg"
                 : "libavcodec is not here. Install it with Homebrew: brew install ffmpeg";
}
#else
static const char *load_error(int found)
{
    if (sizeof(void *) == 8)
        return found ? "the 64-bit libavcodec here cannot play it. Install the full version with WMA v2 support"
                     : "install your system's 64-bit libavcodec with WMA v2 support";
    return found ? "the 32-bit libavcodec here cannot play it. On Fedora install libavcodec-freeworld.i686 "
                   "from RPM Fusion, elsewhere your system's full libavcodec, the 32-bit one"
                 : "the 32-bit libavcodec is not installed. Install libavcodec60:i386 on Ubuntu 24.04 and Mint 22 "
                   "(another number on other releases and on Debian), libavcodec-free.i686 on Fedora, "
                   "libavcodec62-32bit on openSUSE, lib32-ffmpeg from the AUR on Arch";
}
#endif
#endif

/* Tries supported libavcodec names newest first by default, requiring all the calls above.
   Some distributions omit the WMA v2 decoder, so skip any library without it.
   Android uses the app's library. Elsewhere HALO2_PORT_SOUND_MUSIC_LIBRARY selects a single library,
   including the test stand-in. docs/music.md gives the package names. */
static const char *load(void)
{
    const char *path = library_path();
    const char *const *name = path ? &path : library_names;
    unsigned count = path ? 1 : sizeof(library_names) / sizeof(library_names[0]);
    int found = 0;
    for (unsigned i = 0; i < count; ++i) {
        void *loaded = dlopen(name[i], RTLD_NOW | RTLD_LOCAL);
        if (!loaded)
            continue;
        found = 1;
        if (usable(loaded))
            return NULL;
        dlclose(loaded);
    }
    return load_error(found);
}

/* An open decoder. LEAD_IN counts the pairs still to leave out at the start. With HOLDS_FRAME the library keeps
   the last frame that begins in a block until the next block comes. */
struct decoder {
    void *context;
    struct av_packet *packet;
    struct av_frame *frame;
    unsigned channels, block, lead_in;
    int checking_silence, holds_frame;
};

static void close_decoder(void *made)
{
    struct decoder *d = made;
    if (d->context)
        library.free_context(&d->context);
    if (d->packet)
        library.packet_free(&d->packet);
    if (d->frame)
        library.frame_free(&d->frame);
    free(d);
}

/* Some versions of libavcodec drop two frames by default.
   Ask for all of them so we can inspect the first. */
static void *open_decoder(const struct sound_music_form *form)
{
    const struct av_codec *codec = library.find_decoder_by_name("wmav2");
    struct av_parameters *given = library.parameters_alloc();
    struct decoder *d = calloc(1, sizeof(*d));
    int good = 0;
    if (d && given && (given->extradata = library.mallocz(sizeof(form->settings) + buffer_padding)) != NULL) {
        given->type = codec->type;
        given->id = codec->id;
        given->tag = music_kind;
        memcpy(given->extradata, form->settings, sizeof(form->settings));
        given->extradata_size = sizeof(form->settings);
        d->channels = form->channels;
        d->block = form->block;
        d->lead_in = frame_pairs;
        d->checking_silence = 1;
        d->holds_frame = form->settings[settings_options] & option_frames_cross_blocks;
        d->context = library.alloc_context(codec);
        d->packet = library.packet_alloc();
        d->frame = library.frame_alloc();
        good = d->context && d->packet && d->frame && library.parameters_to_context(d->context, given) >= 0 &&
               library.opt_set_int(d->context, "ar", form->rate, 0) >= 0 &&
               library.opt_set_int(d->context, "b", form->bytes_a_second * 8, 0) >= 0 &&
               library.opt_set_int(d->context, "block_align", form->block, 0) >= 0 &&
               library.opt_set(d->context, "flags2", "+skip_manual", 0) >= 0 &&
               /* the channels by name, or in the older versions by number */
               (library.opt_set(d->context, "ch_layout", form->channels == 2 ? "stereo" : "mono", 0) >= 0 ||
                library.opt_set_int(d->context, "ac", form->channels, 0) >= 0) &&
               library.open(d->context, codec, NULL) >= 0;
    }
    if (given)
        library.parameters_free(&given);
    if (d && !good) {
        close_decoder(d);
        d = NULL;
    }
    return d;
}

/* Keep each sample in the library's units so a small nonzero float
   still counts when we test for silence. */
static double decoded_sample(const struct av_frame *frame, unsigned channels, unsigned channel, unsigned i)
{
    switch (frame->format) {
    case format_s16: return ((const int16_t *)frame->data[0])[channels * i + channel];
    case format_s16_planar: return ((const int16_t *)frame->data[channel])[i];
    case format_float: return ((const float *)frame->data[0])[channels * i + channel];
    case format_float_planar: return ((const float *)frame->data[channel])[i];
    }
    return 0;
}

static int16_t sample(const struct av_frame *frame, unsigned channels, unsigned channel, unsigned i)
{
    double value = decoded_sample(frame, channels, channel, i);
    if (frame->format == format_float || frame->format == format_float_planar)
        return sound_music_sample(value);
    return (int16_t)value;
}

/* Always skip the first 2,048 pairs. Only if every sample was zero
   skip another 2,048. A library call can straddle either boundary. */
static unsigned skip_lead_in(struct decoder *d, unsigned samples)
{
    unsigned skip = samples < d->lead_in ? samples : d->lead_in;
    for (unsigned i = 0; d->checking_silence && i < skip; ++i)
        for (unsigned ch = 0; ch < d->channels; ++ch)
            if (decoded_sample(d->frame, d->channels, ch, i) != 0)
                d->checking_silence = 0;
    if (d->checking_silence && skip == d->lead_in) {
        d->checking_silence = 0;
        d->lead_in += frame_pairs;
        skip = samples < d->lead_in ? samples : d->lead_in;
    }
    d->lead_in -= skip;
    return skip;
}

/* Fills the library's packet with a block of COUNT bytes. If BYTES is NULL, the header signals one
   new frame and no continuation of the previous frame. All bytes after the header are zero.
   Returns 0 if memory runs out. */
static int fill_packet(struct decoder *d, const uint8_t *bytes, unsigned count)
{
    if (library.new_packet(d->packet, (int)count) < 0)
        return 0;
    if (bytes) {
        memcpy(d->packet->data, bytes, count);
    } else {
        memset(d->packet->data, 0, count);
        d->packet->data[0] = 1; /* the low four bits count the frames that begin in the block */
    }
    return 1;
}

/* Appends the library's decoded frame, d->frame, as stereo pairs, without what is left of the lead-in. A mono sample
   goes to both channels. Returns 0 if memory runs out. */
static int append_frame(struct decoder *d, struct sound_music_pairs *sound)
{
    unsigned samples = d->frame->nb_samples > 0 ? (unsigned)d->frame->nb_samples : 0;
    unsigned left_out = skip_lead_in(d, samples);
    int16_t (*room)[2] = sound_music_room(sound, samples - left_out);
    if (!room)
        return 0;
    for (unsigned i = left_out; i < samples; ++i, ++room) {
        (*room)[0] = sample(d->frame, d->channels, 0, i);
        (*room)[1] = d->channels == 2 ? sample(d->frame, d->channels, 1, i) : (*room)[0];
    }
    sound->count += samples - left_out;
    return 1;
}

/* Sends one compressed block and appends the available samples after skipping the lead-in.
   At the end, with BYTES NULL, it returns 1
   without sending a block if frames cannot cross blocks. Otherwise an empty block makes the library give the
   frame it holds. Draining the library would lose that frame: FFmpeg 6.1 then gives
   the fading rest of the one before it. EAGAIN asks for more input.
   A receive error after a frame leaves the block successful. On failure
   whole_block discards the block's pairs and tries to supply silence.
   The final call from next_packet keeps any pairs already appended. */
static int decode(void *made, const uint8_t *bytes, unsigned count, struct sound_music_pairs *sound)
{
    struct decoder *d = made;
    if (!bytes && !d->holds_frame)
        return 1;
    if (!fill_packet(d, bytes, bytes ? count : d->block))
        return 0;
    int sent = library.send_packet(d->context, d->packet);
    library.packet_unref(d->packet);
    if (sent < 0)
        return 0;
    int result, received = 0;
    while ((result = library.receive_frame(d->context, d->frame)) >= 0) {
        if (!append_frame(d, sound))
            return 0;
        received = 1;
    }
    return received || result == -EAGAIN;
}

const struct sound_music_host sound_music_host = {
#ifdef __ANDROID__
    "the app's libavcodec", "Install the app's newest version",
#elif defined(__i386__)
    "libavcodec, the 32-bit one", "Install your system's newest one",
#else
    "libavcodec", "Install your system's newest one",
#endif
    load, open_decoder, decode, close_decoder
};
#endif
