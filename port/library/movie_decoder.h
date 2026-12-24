/* The films' decoder: FFmpeg's libavcodec and libavutil, loaded at run
   time, as port/sound loads the first for the game's music. Their calls
   are found by name. Of their records only the first fields are read,
   which have kept their places in every version named here; everything
   after them is set by the library's own setting names. A part of movie.c
   and included by it alone (see film_file.h for why).

   The two files are looked for beside the program first, by their full
   path, and then in the system, and nowhere else: on Linux the system is
   what the loader finds by the plain name; on Windows it is the system's
   own folder, by its full path, so neither the folder the program was
   started from nor the search path is ever asked. */
#ifndef PORT_LIBRARY_MOVIE_DECODER_H
#define PORT_LIBRARY_MOVIE_DECODER_H

/* What the library's records begin with, by its public description. */
struct library_codec { const char *name, *full_name; int type, id; };
struct library_form { int type, id; uint32_t tag; uint8_t *settings; int settings_bytes; };
struct library_block { void *owner; int64_t shown, decoded; uint8_t *data; int size; };
struct library_frame { uint8_t *data[8]; int line[8]; uint8_t **planes; int width, height, samples, kind; };
/* The picture kinds the films' decoder gives: three planes, the two of
   colour at half the width and height, without or with a fourth plane.
   The sample kinds: 16-bit or float, the channels together or apart. */
enum { kind_planes = 0, kind_planes_and_cover = 33 };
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
    int (*receive)(void *, struct library_frame *);
    void (*restart)(void *);
    struct library_frame *(*frame_make)(void);
    void (*frame_unmake)(struct library_frame **);
    void *(*memory)(size_t);
    int (*set_number)(void *, const char *, int64_t, int);
    int (*set_text)(void *, const char *, const char *, int);
    void (*messages)(int);
} film_library;

static const struct { void *call; const char *name; } film_calls[] = {
    {&film_library.find, "avcodec_find_decoder_by_name"}, {&film_library.make, "avcodec_alloc_context3"},
    {&film_library.unmake, "avcodec_free_context"}, {&film_library.form_make, "avcodec_parameters_alloc"},
    {&film_library.form_unmake, "avcodec_parameters_free"},
    {&film_library.form_give, "avcodec_parameters_to_context"}, {&film_library.open, "avcodec_open2"},
    {&film_library.block_make, "av_packet_alloc"}, {&film_library.block_unmake, "av_packet_free"},
    {&film_library.block_room, "av_new_packet"}, {&film_library.block_empty, "av_packet_unref"},
    {&film_library.send, "avcodec_send_packet"}, {&film_library.receive, "avcodec_receive_frame"},
    {&film_library.restart, "avcodec_flush_buffers"}, {&film_library.frame_make, "av_frame_alloc"},
    {&film_library.frame_unmake, "av_frame_free"}, {&film_library.memory, "av_mallocz"},
    {&film_library.set_number, "av_opt_set_int"}, {&film_library.set_text, "av_opt_set"},
    {&film_library.messages, "av_log_set_level"},
};

/* The decoders a film needs, by the library's names for them. */
static const char film_picture_name[] = "binkvideo";
static const char *const film_sound_names[2] = {"binkaudio_rdft", "binkaudio_dct"};

/* The versions whose records begin as above, the newest first, each with
   the version of the second file that belongs to it. */
static const struct film_pair { const char *codec, *tools; } film_pairs[] = {
#ifdef _WIN32
    {"avcodec-63.dll", "avutil-61.dll"}, {"avcodec-62.dll", "avutil-60.dll"}, {"avcodec-61.dll", "avutil-59.dll"},
    {"avcodec-60.dll", "avutil-58.dll"}, {"avcodec-59.dll", "avutil-57.dll"}, {"avcodec-58.dll", "avutil-56.dll"},
#else
    {"libavcodec.so.63", "libavutil.so.61"}, {"libavcodec.so.62", "libavutil.so.60"},
    {"libavcodec.so.61", "libavutil.so.59"}, {"libavcodec.so.60", "libavutil.so.58"},
    {"libavcodec.so.59", "libavutil.so.57"}, {"libavcodec.so.58", "libavutil.so.56"},
#endif
};

/* 1 when the two loaded files have the calls and the films' decoders. A
   call is asked of the first file and then of the second: on Linux the
   first answers for both, on Windows each answers for itself alone. */
static int film_library_usable(void *codec, void *tools)
{
    unsigned i;
    for (i = 0; i < sizeof(film_calls) / sizeof(film_calls[0]); ++i) {
        void *found = dlsym(codec, film_calls[i].name);
        if (!found && tools)
            found = dlsym(tools, film_calls[i].name);
        if (!found)
            return 0;
        memcpy(film_calls[i].call, &found, sizeof(found));
    }
    film_library.messages(-8); /* none of its own lines */
    return film_library.find(film_picture_name) && film_library.find(film_sound_names[0]) &&
           film_library.find(film_sound_names[1]);
}

/* The pair in FOLDER, each by its full path, the second file first so
   that the first finds it loaded: 1 when it is usable (and stays loaded),
   0 when it is not there, -1 when it is there and cannot play the films. */
static int film_library_in(const char *folder, const struct film_pair *pair)
{
    char path[2][1200];
    void *tools, *codec;
#ifdef _WIN32
    const char *between = "\\";
#else
    const char *between = "/";
#endif
    if (snprintf(path[0], sizeof(path[0]), "%s%s%s", folder, between, pair->tools) >= (int)sizeof(path[0]) ||
        snprintf(path[1], sizeof(path[1]), "%s%s%s", folder, between, pair->codec) >= (int)sizeof(path[1]))
        return 0;
    tools = dlopen(path[0], RTLD_NOW | RTLD_LOCAL);
    codec = tools ? dlopen(path[1], RTLD_NOW | RTLD_LOCAL) : NULL;
    if (codec && film_library_usable(codec, tools))
        return 1;
    if (codec)
        dlclose(codec);
    if (tools)
        dlclose(tools);
    return codec ? -1 : 0;
}

/* The folder the program's own file is in: 1, or 0 when it has no name. */
static int film_program_folder(char *folder, size_t size)
{
#ifdef _WIN32
    return port_host_program_folder(folder, size) == 0;
#elif defined(__ANDROID__)
	/* The process belongs to the system. Look only in the app's library namespace. */
	(void)folder;
	(void)size;
	return 0;
#else
    ssize_t length = readlink("/proc/self/exe", folder, size - 1);
    if (length <= 0 || (size_t)length >= size - 1)
        return 0;
    while (length > 1 && folder[length - 1] != '/')
        --length;
    folder[length > 1 ? length - 1 : length] = 0;
    return 1;
#endif
}

/* NULL when the library is loaded, else what is missing and what a player
   can do about it. */
static const char *film_library_load(void)
{
    char folder[1024];
    int found = 0, got;
    unsigned i;
    if (film_program_folder(folder, sizeof(folder))) {
        for (i = 0; i < sizeof(film_pairs) / sizeof(film_pairs[0]); ++i) {
            if ((got = film_library_in(folder, &film_pairs[i])) > 0)
                return NULL;
            found |= got < 0;
        }
    }
#ifdef _WIN32
    {
        /* the system's own folder, asked of the system by the call's name */
        unsigned (__stdcall *system_folder)(char *, unsigned) = NULL;
        void *kernel = dlopen("kernel32.dll", RTLD_NOW);
        unsigned length;
        if (kernel)
            *(void **)&system_folder = dlsym(kernel, "GetSystemDirectoryA");
        length = system_folder ? system_folder(folder, sizeof(folder)) : 0;
        for (i = 0; length && length < sizeof(folder) && i < sizeof(film_pairs) / sizeof(film_pairs[0]); ++i) {
            if ((got = film_library_in(folder, &film_pairs[i])) > 0)
                return NULL;
            found |= got < 0;
        }
    }
    return found ? "the avcodec and avutil files here have no decoder for the films. Put the two files that came "
                   "with the port beside the program again"
                 : "the two files of the films' decoder (avcodec and avutil, which come with the port) are not "
                   "beside the program";
#else
    for (i = 0; i < sizeof(film_pairs) / sizeof(film_pairs[0]); ++i) {
        void *codec = dlopen(film_pairs[i].codec, RTLD_NOW | RTLD_LOCAL);
        if (codec && film_library_usable(codec, NULL))
            return NULL;
        if (codec)
            dlclose(codec);
        found |= codec != NULL;
    }
#ifdef __ANDROID__
	return found ? "no film decoder in libavcodec" : "no libavcodec in the app";
#else
    return found ? "the 32-bit libavcodec here has no decoder for the films. On Fedora install "
                   "libavcodec-freeworld.i686 from RPM Fusion, elsewhere your system's full libavcodec, the 32-bit one"
                 : "the 32-bit libavcodec is not installed. Install libavcodec60:i386 on Ubuntu 24.04 and Mint 22 "
                   "(another number on other releases and on Debian), libavcodec-free.i686 on Fedora, "
                   "libavcodec62-32bit on openSUSE, lib32-ffmpeg from the AUR on Arch";
#endif
#endif
}

/* The library is looked for once in a run; what it said stays. */
static pthread_once_t film_library_once = PTHREAD_ONCE_INIT;
static const char *film_library_missing;

static void film_library_look(void)
{
    film_library_missing = film_library_load();
}

static const char *film_library_ready(void)
{
    pthread_once(&film_library_once, film_library_look);
    return film_library_missing;
}

/* ---- one decoder ---- */

struct film_decoder {
    void *context;
    struct library_block *block;
    struct library_frame *frame;
};

static void film_decoder_close(struct film_decoder *d)
{
    if (d->context)
        film_library.unmake(&d->context);
    if (d->block)
        film_library.block_unmake(&d->block);
    if (d->frame)
        film_library.frame_unmake(&d->frame);
}

/* A decoder by NAME with the film's signature as its tag and four bytes
   of settings, made and not yet opened: 1 when it is there. */
static int film_decoder_make(struct film_decoder *d, const char *name, uint32_t tag, uint32_t settings,
                             const struct library_codec **codec)
{
    struct library_form *form = film_library.form_make();
    int good = 0;
    memset(d, 0, sizeof(*d));
    *codec = film_library.find(name);
    if (*codec && form && (form->settings = film_library.memory(4 + library_margin)) != NULL) {
        form->type = (*codec)->type;
        form->id = (*codec)->id;
        form->tag = tag;
        form->settings[0] = (uint8_t)settings;
        form->settings[1] = (uint8_t)(settings >> 8);
        form->settings[2] = (uint8_t)(settings >> 16);
        form->settings[3] = (uint8_t)(settings >> 24);
        form->settings_bytes = 4;
        d->context = film_library.make(*codec);
        d->block = film_library.block_make();
        d->frame = film_library.frame_make();
        good = d->context && d->block && d->frame && film_library.form_give(d->context, form) >= 0;
    }
    if (form)
        film_library.form_unmake(&form);
    return good;
}

/* The pictures' decoder for a film of this signature, flags and size. */
static int film_picture_open(struct film_decoder *d, uint32_t tag, uint32_t flags, unsigned width, unsigned height)
{
    const struct library_codec *codec;
    char size[32];
    snprintf(size, sizeof(size), "%ux%u", width, height);
    if (film_decoder_make(d, film_picture_name, tag, flags, &codec) &&
        film_library.set_text(d->context, "video_size", size, 0) >= 0 &&
        film_library.set_number(d->context, "threads", 1, 0) >= 0 && film_library.open(d->context, codec, NULL) >= 0)
        return 1;
    film_decoder_close(d);
    return 0;
}

/* A decoded picture: three planes (brightness, then the two colour
   differences at half the width and height), each with its own row
   length. They are the library's and stay until the next decode. */
struct film_picture {
    const uint8_t *plane[3];
    int row[3];
};

/* One frame's picture bytes decoded: 1, or 0 when the library refused
   them or gave a picture of another size or kind. */
static int film_picture_decode(struct film_decoder *d, const uint8_t *bytes, unsigned count, unsigned width,
                               unsigned height, struct film_picture *picture)
{
    const struct library_frame *frame = d->frame;
    int sent, i;
    if (!count || count > 0x7fffffff - library_margin || film_library.block_room(d->block, (int)count) < 0)
        return 0;
    memcpy(d->block->data, bytes, count);
    sent = film_library.send(d->context, d->block);
    film_library.block_empty(d->block);
    if (sent < 0 || film_library.receive(d->context, d->frame) < 0)
        return 0;
    if (frame->width != (int)width || frame->height != (int)height ||
        (frame->kind != kind_planes && frame->kind != kind_planes_and_cover))
        return 0;
    for (i = 0; i < 3; ++i) {
        /* the colour planes cover a width or height that is odd, too */
        int needed = i ? (int)((width + 1) / 2) : (int)width;
        if (!frame->data[i] || frame->line[i] < needed)
            return 0;
        picture->plane[i] = frame->data[i];
        picture->row[i] = frame->line[i];
    }
    return 1;
}

/* The sound's decoder for a film of this signature: the track's rate, its
   channels and which of the two transforms it was written with. */
static int film_sound_open(struct film_decoder *d, uint32_t tag, unsigned rate, unsigned channels, int cosine)
{
    const struct library_codec *codec;
    /* the track's settings are the film's signature, by which the decoder
       tells the first revision's packing from the later ones' */
    if (film_decoder_make(d, film_sound_names[cosine != 0], 0, tag, &codec) &&
        film_library.set_number(d->context, "ar", rate, 0) >= 0 &&
        /* the channels by name, or in the older versions by number */
        (film_library.set_text(d->context, "ch_layout", channels == 2 ? "stereo" : "mono", 0) >= 0 ||
         film_library.set_number(d->context, "ac", channels, 0) >= 0) &&
        film_library.open(d->context, codec, NULL) >= 0)
        return 1;
    film_decoder_close(d);
    return 0;
}

static int16_t film_sample(float value)
{
    float scaled = value * 32768.0f;
    return scaled >= 32767.0f ? 32767 : scaled <= -32768.0f ? -32768 : (int16_t)lrintf(scaled);
}

/* One channel's sample of the library's sound. */
static int16_t film_sound_sample(const struct library_frame *sound, unsigned channels, unsigned channel, unsigned i)
{
    switch (sound->kind) {
    case kind_words: return ((const int16_t *)sound->data[0])[channels * i + channel];
    case kind_words_apart: return ((const int16_t *)sound->planes[channel])[i];
    case kind_floats: return film_sample(((const float *)sound->data[0])[channels * i + channel]);
    case kind_floats_apart: return film_sample(((const float *)sound->planes[channel])[i]);
    }
    return 0;
}

/* One sound packet decoded and handed on in pieces as 16-bit samples, the
   channels side by side, MOST frames of it at most (what the packet says
   it holds). Return 0 when the host cannot hold the packet or TAKE
   asks to stop. */
typedef int (*film_sound_taker)(void *context, const int16_t *samples, unsigned frames);

static int film_sound_decode(struct film_decoder *d, const uint8_t *packet, unsigned bytes, unsigned channels,
                             unsigned most, film_sound_taker take, void *context)
{
    enum { piece = 512 };
    int16_t samples[piece * 2];
    int sent;
    if (bytes < 4 || bytes > 0x7fffffff - library_margin || film_library.block_room(d->block, (int)bytes) < 0)
        return 0;
    memcpy(d->block->data, packet, bytes);
    sent = film_library.send(d->context, d->block);
    film_library.block_empty(d->block);
    if (sent < 0)
        return 1; /* a packet the decoder refuses gives nothing; the caller makes up for it */
    while (film_library.receive(d->context, d->frame) >= 0) {
        unsigned count = d->frame->samples > 0 ? (unsigned)d->frame->samples : 0, at = 0;
        if (count > most)
            count = most;
        most -= count;
        while (at < count) {
            unsigned now = count - at < piece ? count - at : piece, i;
            for (i = 0; i < now; ++i) {
                samples[i * channels] = film_sound_sample(d->frame, channels, 0, at + i);
                if (channels == 2)
                    samples[i * 2 + 1] = film_sound_sample(d->frame, channels, 1, at + i);
            }
            if (!take(context, samples, now))
                return 0;
            at += now;
        }
    }
    return 1;
}

#endif
