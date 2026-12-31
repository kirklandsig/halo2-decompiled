/* Stands in for libavcodec in the music tests, supplying the calls that
   music_linux.c looks up. music_test_decoder.h describes the samples and the
   MUSIC_STAND_IN_ settings. */
#define _GNU_SOURCE /* dladdr */
#include "music_test_decoder.h"
#include <dlfcn.h>
#define EXPORT __attribute__((visibility("default")))

/* The library's records as far as music_linux.c uses them: the decoder, the
   music's form, a block to decode and the sound of one. The real ones go on, so
   the last three are made with room to spare. */
struct codec { const char *name, *full_name; int type, id; };
struct form { int type, id; uint32_t tag; uint8_t *settings; int settings_bytes; };
struct block { void *owner; int64_t shown, decoded; uint8_t *data; int size; };
struct sound { uint8_t *data[8]; int line[8]; uint8_t **planes; int width, height, samples, kind; };
enum { form_room = 256, block_room = 256, sound_room = 1024, buffer_padding = 64 };
/* The stand-in gives each channel a separate array from format 5 on,
   even for format numbers the reader does not recognize. */
enum { format_float = 3, first_planar_format = 5, format_float_planar = 8 };
/* Its errors are the system's numbers below zero: EAGAIN, ENOMEM and EINVAL. */
enum { no_sound_yet = -11, no_memory = -12, wrong_form = -22 };
enum { music_kind = 0x161 }; /* the format's number in the music's header */

/* An open decoder, whose record music_linux.c does not look into. HELD is the
   number of the block that waits for the next one. READY is the number of the
   block whose sound can be taken. Each is -1 for none. LEAVES_OUT counts the
   blocks at the start whose sound it keeps to itself. After a drain FADING
   says that READY is not whole. */
struct context {
    int channels, rate, bits_a_second, block, opened, leaves_out, fading;
    uint8_t settings[settings_bytes];
    long held, ready;
};
/* In the fifth byte of the settings: a block waits for the next one. */
enum { settings_options = 4, option_frames_cross_blocks = 2 };
/* The stand-in uses one block for each frame FFmpeg 6.1 leaves out at the start. */
enum { lead_in_blocks = 2 };

enum { media_audio = 1, codec_wma_v2 = 86024 };
static const struct codec codec = {"wmav2", "stand-in", media_audio, codec_wma_v2};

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
    if (of != &codec)
        return NULL;
    struct context *c = calloc(1, sizeof(*c));
    if (c) {
        c->held = c->ready = -1;
        c->leaves_out = getenv("MUSIC_STAND_IN_OLDER") ? 0 : lead_in_blocks;
    }
    return c;
}

EXPORT void avcodec_free_context(struct context **c)
{
    if (*c && (*c)->opened)
        record_close();
    free(*c);
    *c = NULL;
}

EXPORT struct form *avcodec_parameters_alloc(void) { return calloc(1, form_room); }

EXPORT void avcodec_parameters_free(struct form **f)
{
    free((*f)->settings);
    free(*f);
    *f = NULL;
}

EXPORT int avcodec_parameters_to_context(struct context *c, const struct form *f)
{
    if (f->type != codec.type || f->id != codec.id || f->tag != music_kind || f->settings_bytes != settings_bytes)
        return wrong_form;
    memcpy(c->settings, f->settings, settings_bytes);
    return 0;
}

EXPORT int av_opt_set_int(struct context *c, const char *name, int64_t number, int flags)
{
    if (flags)
        return -1;
    if (!strcmp(name, "ar"))
        c->rate = (int)number;
    else if (!strcmp(name, "b"))
        c->bits_a_second = (int)number;
    else if (!strcmp(name, "block_align"))
        c->block = (int)number;
    else if (!strcmp(name, "ac"))
        c->channels = (int)number;
    else
        return -1;
    return 0;
}

EXPORT int av_opt_set(struct context *c, const char *name, const char *text, int flags)
{
    if (!strcmp(name, "flags2") && !strcmp(text, "+skip_manual") && !flags) {
        c->leaves_out = 0;
        return 0;
    }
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
    record_open(c->channels, c->rate, c->bits_a_second / 8, c->block, c->settings);
    c->opened = 1;
    return 0;
}

EXPORT struct block *av_packet_alloc(void) { return calloc(1, block_room); }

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
    b->data = calloc(1, (size_t)size + buffer_padding);
    b->size = size;
    return b->data ? 0 : no_memory;
}

/* Return true if the first byte is exactly 1 and every other byte is zero.
   Only the low four bits of the first byte give the frame count. */
static int is_head_alone(const struct block *b)
{
    int empty = b->data[0] == 1;
    for (int i = 1; i < b->size; ++i)
        empty &= !b->data[i];
    return empty;
}

/* Accepts a block and makes the previous one ready for output. A block
   recognized by is_head_alone adds no sound. If frames cannot cross block
   boundaries, the current block is ready at once. NULL drains the
   decoder, and the held block does not come out whole: it has half its strength,
   where FFmpeg 6.1 gives a fading sound. With MUSIC_STAND_IN_OLDER nothing
   comes. Returns 0 on success. A wrong size or a fifth byte of 255 returns -1
   and leaves both blocks unchanged. */
EXPORT int avcodec_send_packet(struct context *c, const struct block *b)
{
    if (b && (b->size != c->block || b->data[4] == 255))
        return -1;
    c->fading = !b;
    if (!b && getenv("MUSIC_STAND_IN_OLDER"))
        c->held = -1;
    long given = !b || is_head_alone(b) ? -1 : (long)sound_le32(b->data);
    int waits = c->settings[settings_options] & option_frames_cross_blocks;
    c->ready = waits || !b ? c->held : given;
    c->held = given;
    return 0;
}

EXPORT struct sound *av_frame_alloc(void) { return calloc(1, sound_room); }

static void free_sample_arrays(struct sound *s)
{
    free(s->data[0]);
    free(s->data[1]);
    s->data[0] = s->data[1] = NULL;
}

EXPORT void av_frame_free(struct sound **s)
{
    free_sample_arrays(*s);
    free(*s);
    *s = NULL;
}

/* Special blocks for the lead-in tests. A mark is a single nonzero
   sample at the very end of the right channel. The long block crosses
   both frame boundaries in one call. */
enum { silence = 100, half_silent, half_marked, three_frames, faint, failed_output };

EXPORT int avcodec_receive_frame(struct context *c, struct sound *s)
{
    const char *kind = getenv("MUSIC_STAND_IN_KIND");
    free_sample_arrays(s);
    if (c->ready >= 0 && c->leaves_out) {
        --c->leaves_out;
        c->ready = -1;
    }
    if (c->ready < 0)
        return no_sound_yet;
    if (c->ready == failed_output) {
        c->ready = -1;
        return wrong_form;
    }
    s->kind = kind ? atoi(kind) : format_float_planar;
    unsigned pairs = block_pairs;
    if (c->ready == half_silent || c->ready == half_marked)
        pairs /= 2;
    if (c->ready == three_frames)
        pairs *= 3;
    s->samples = (int)pairs;
    int apart = s->kind >= first_planar_format;
    int floats = s->kind == format_float || s->kind == format_float_planar;
    for (int channel = 0; channel < c->channels; ++channel) {
        uint8_t **data = &s->data[apart ? channel : 0];
        if (!*data)
            *data = calloc(pairs * 2, sizeof(float));
        for (unsigned k = 0; k < pairs; ++k) {
            unsigned at = apart ? k : k * (unsigned)c->channels + (unsigned)channel;
            int sample = known_sample((unsigned)c->ready, k, channel) / (c->fading ? 2 : 1);
            if (c->ready == silence || c->ready == half_silent)
                sample = 0;
            if (c->ready == half_marked)
                sample = channel == 1 && k == pairs - 1;
            if (c->ready == three_frames)
                sample = k < block_pairs ? 0 : 1;
            if (floats)
                ((float *)*data)[at] = c->ready == faint ? 1e-9f : (float)sample / 32768;
            else
                ((int16_t *)*data)[at] = (int16_t)sample;
        }
    }
    c->ready = -1;
    return 0;
}

EXPORT void *av_mallocz(size_t size) { return calloc(1, size); }
EXPORT void av_log_set_level(int level) { (void)level; }
