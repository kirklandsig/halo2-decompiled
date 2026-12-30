/* Loads FFmpeg's libavcodec and libavutil once at run time for movie.c.
   Start at film_library_ready to follow the search for the libraries.
   Each film has its own picture decoder and, if sound is enabled, a sound decoder.
   Start at film_picture_open and film_sound_open to see how each decoder is set up. */
#ifndef PORT_LIBRARY_MOVIE_DECODER_H
#define PORT_LIBRARY_MOVIE_DECODER_H

/* The first fields of AVCodec, AVCodecParameters, AVPacket and AVFrame, which are
   the same in every version below. The decoder sets options by name on
   a separate object, the codec context (decoder->context). */
struct library_codec { const char *name, *full_name; int type, id; };
struct library_parameters { int type, id; uint32_t tag; uint8_t *settings; int settings_bytes; };
struct library_packet { void *owner; int64_t shown, decoded; uint8_t *data; int size; };
struct library_frame { uint8_t *data[8]; int line[8]; uint8_t **planes; int width, height, samples, kind; };
/* FFmpeg's output format numbers. Each chroma plane has half the picture's
   width and height, rounded up. Some pictures also have an alpha plane.
   Sound samples are 16-bit integers or floats, interleaved or in separate
   planes for each channel. */
enum { kind_yuv420 = 0, kind_yuva420 = 33 };
enum { kind_s16 = 1, kind_float = 3, kind_s16_planar = 6, kind_float_planar = 8 };
/* The decoder may read this many bytes past the end of its input. */
enum { library_padding = 64 };

static struct {
	const struct library_codec *(*find)(const char *);
	void *(*allocate_context)(const struct library_codec *);
	void (*free_context)(void **);
	struct library_parameters *(*allocate_parameters)(void);
	void (*free_parameters)(struct library_parameters **);
	int (*apply_parameters)(void *, const struct library_parameters *);
	int (*open)(void *, const struct library_codec *, void **);
	struct library_packet *(*allocate_packet)(void);
	void (*free_packet)(struct library_packet **);
	int (*new_packet)(struct library_packet *, int);
	void (*unref_packet)(struct library_packet *);
	int (*send)(void *, const struct library_packet *);
	int (*receive)(void *, struct library_frame *);
	void (*flush)(void *);
	struct library_frame *(*allocate_frame)(void);
	void (*free_frame)(struct library_frame **);
	void *(*memory)(size_t);
	int (*set_number)(void *, const char *, int64_t, int);
	int (*set_text)(void *, const char *, const char *, int);
	void (*messages)(int);
} film_library;

/* Each call's field of film_library and its name in FFmpeg. film_test_decoder.c makes its own table of them. */
#define FILM_LIBRARY_CALLS(CALL) \
	CALL(find, avcodec_find_decoder_by_name) \
	CALL(allocate_context, avcodec_alloc_context3) \
	CALL(free_context, avcodec_free_context) \
	CALL(allocate_parameters, avcodec_parameters_alloc) \
	CALL(free_parameters, avcodec_parameters_free) \
	CALL(apply_parameters, avcodec_parameters_to_context) \
	CALL(open, avcodec_open2) \
	CALL(allocate_packet, av_packet_alloc) \
	CALL(free_packet, av_packet_free) \
	CALL(new_packet, av_new_packet) \
	CALL(unref_packet, av_packet_unref) \
	CALL(send, avcodec_send_packet) \
	CALL(receive, avcodec_receive_frame) \
	CALL(flush, avcodec_flush_buffers) \
	CALL(allocate_frame, av_frame_alloc) \
	CALL(free_frame, av_frame_free) \
	CALL(memory, av_mallocz) \
	CALL(set_number, av_opt_set_int) \
	CALL(set_text, av_opt_set) \
	CALL(messages, av_log_set_level)

#define FILM_CALL(field, ffmpeg_name) {&film_library.field, #ffmpeg_name},
static const struct { void *call; const char *name; } film_calls[] = {FILM_LIBRARY_CALLS(FILM_CALL)};
#undef FILM_CALL

/* The decoders' names; a film's track says which of the two for sound it needs. */
static const char film_picture_name[] = "binkvideo";
static const char *const film_sound_names[2] = {"binkaudio_rdft", "binkaudio_dct"};

/* Matching library versions, newest first. On the Mac, port_mac_dlopen
   translates Linux library names at run time (port/macos/host/compat.c). */
static const struct film_pair { const char *codec, *utility; } film_pairs[] = {
#ifdef _WIN32
	{"avcodec-63.dll", "avutil-61.dll"}, {"avcodec-62.dll", "avutil-60.dll"}, {"avcodec-61.dll", "avutil-59.dll"},
	{"avcodec-60.dll", "avutil-58.dll"}, {"avcodec-59.dll", "avutil-57.dll"}, {"avcodec-58.dll", "avutil-56.dll"},
#elif defined(__ANDROID__)
	{"libavcodec.so", "libavutil.so"},
#else
	{"libavcodec.so.63", "libavutil.so.61"}, {"libavcodec.so.62", "libavutil.so.60"},
	{"libavcodec.so.61", "libavutil.so.59"}, {"libavcodec.so.60", "libavutil.so.58"},
	{"libavcodec.so.59", "libavutil.so.57"}, {"libavcodec.so.58", "libavutil.so.56"},
	{"libavcodec.so.58.134", "libavutil.so.56.70"}, /* openSUSE Leap 15.6 */
#endif
};

/* Fills film_library; 0 when a call or a decoder is missing. Linux finds the
   utility library's calls through the codec library, Windows only in their own. */
static int film_library_usable(void *codec, void *utility)
{
	unsigned i;
	for (i = 0; i < sizeof(film_calls) / sizeof(film_calls[0]); ++i) {
		void *found = dlsym(codec, film_calls[i].name);
		if (!found && utility)
			found = dlsym(utility, film_calls[i].name);
		if (!found)
			return 0;
		memcpy(film_calls[i].call, &found, sizeof(found));
	}
	film_library.messages(-8); /* none of its own lines */
	return film_library.find(film_picture_name) && film_library.find(film_sound_names[0]) &&
		film_library.find(film_sound_names[1]);
}

#ifdef _WIN32
static const char film_separator[] = "\\";
#else
static const char film_separator[] = "/";
#endif

/* Loads and checks a pair of FFmpeg libraries, keeping them loaded if they work.
   Loads the utility library first so the codec library finds it.
   Returns 1 on success, 0 if either fails to load, or -1 if a required call or decoder is missing. */
static int film_load_pair(const char *folder, const struct film_pair *pair)
{
	char utility_path[1200], codec_path[1200];
	void *utility, *codec;
	if (snprintf(utility_path, sizeof(utility_path), "%s%s%s", folder, film_separator, pair->utility)
			>= (int)sizeof(utility_path) ||
		snprintf(codec_path, sizeof(codec_path), "%s%s%s", folder, film_separator, pair->codec)
			>= (int)sizeof(codec_path))
		return 0;
	utility = dlopen(utility_path, RTLD_NOW | RTLD_LOCAL);
	codec = utility ? dlopen(codec_path, RTLD_NOW | RTLD_LOCAL) : NULL;
	if (codec && film_library_usable(codec, utility))
		return 1;
	if (codec)
		dlclose(codec);
	if (utility)
		dlclose(utility);
	return codec ? -1 : 0;
}

/* Return 1 if a pair in folder works. Set *found_unusable to 1 if a pair loads
   but lacks a required function or decoder. Leave earlier failures recorded. */
static int film_search_folder(const char *folder, int *found_unusable)
{
	for (unsigned i = 0; i < sizeof(film_pairs) / sizeof(film_pairs[0]); ++i) {
		int result = film_load_pair(folder, &film_pairs[i]);
		if (result > 0)
			return 1;
		if (result < 0)
			*found_unusable = 1;
	}
	return 0;
}

/* The folder the program lies in; 0 where that is not known or not looked at. */
#ifdef _WIN32
static int film_program_folder(char *folder, size_t size)
{
	return port_host_program_folder(folder, size) == 0;
}
#elif defined(__ANDROID__)
static int film_program_folder(char *folder, size_t size)
{
	(void)folder;
	(void)size;
	return 0;
}
#else
static int film_program_folder(char *folder, size_t size)
{
	ssize_t length = readlink("/proc/self/exe", folder, size - 1);
	if (length <= 0 || (size_t)length >= size - 1)
		return 0;
	while (length > 1 && folder[length - 1] != '/')
		--length;
	folder[length > 1 ? length - 1 : length] = 0;
	return 1;
}
#endif

/* After trying the program folder, Windows permits only the system
   folder. Other systems let the loader find the codec by name. */
#ifdef _WIN32
static const char *film_system_decoder(int found_unusable)
{
	char folder[1024];
	unsigned (__stdcall *system_folder)(char *, unsigned) = NULL;
	void *kernel = dlopen("kernel32.dll", RTLD_NOW);
	if (kernel)
		*(void **)&system_folder = dlsym(kernel, "GetSystemDirectoryA");
	unsigned length = system_folder ? system_folder(folder, sizeof(folder)) : 0;
	if (length && length < sizeof(folder) && film_search_folder(folder, &found_unusable))
		return NULL;
	return found_unusable ? "the avcodec and avutil files here have no decoder for the films. Put the two files that came "
		"with the port beside the program again"
		: "the two files of the films' decoder (avcodec and avutil, which come with the port) are not "
		"beside the program";
}
#else
#ifdef __ANDROID__
static const char *film_decoder_error(int found_unusable)
{
	return found_unusable ? "no film decoder in libavcodec" : "no libavcodec in the app";
}
#elif defined(__APPLE__)
static const char *film_decoder_error(int found_unusable)
{
	return found_unusable ? "the libavcodec here has no decoder for the films. Install Homebrew's: brew install ffmpeg"
		: "libavcodec is not here. Install it with Homebrew: brew install ffmpeg";
}
#else
static const char *film_decoder_error(int found_unusable)
{
	return found_unusable ? "the 32-bit libavcodec here has no decoder for the films. On Fedora install "
		"libavcodec-freeworld.i686 from RPM Fusion, elsewhere your system's full libavcodec, the 32-bit one"
		: "the 32-bit libavcodec is not installed. Install libavcodec60:i386 on Ubuntu 24.04 and Mint 22 "
		"(another number on other releases and on Debian), libavcodec-free.i686 on Fedora, "
		"libavcodec62-32bit on openSUSE, lib32-ffmpeg from the AUR on Arch";
}
#endif

static const char *film_system_decoder(int found_unusable)
{
	for (unsigned i = 0; i < sizeof(film_pairs) / sizeof(film_pairs[0]); ++i) {
		void *codec = dlopen(film_pairs[i].codec, RTLD_NOW | RTLD_LOCAL);
		if (codec && film_library_usable(codec, NULL))
			return NULL;
		if (codec)
			dlclose(codec);
		found_unusable |= codec != NULL;
	}
	return film_decoder_error(found_unusable);
}
#endif

/* Finds and loads the film decoders. Returns NULL on success or a message for the player on failure.
   Tries the program's folder if available, except on Android. Windows then checks only its system folder.
   Other platforms ask the loader for libavcodec by name. */
static const char *film_library_load(void)
{
	char folder[1024];
	int found_unusable = 0;
	if (film_program_folder(folder, sizeof(folder)) && film_search_folder(folder, &found_unusable))
		return NULL;
	return film_system_decoder(found_unusable);
}

/* The search is made once, also when it fails: the menu tries its film again and again. */
static pthread_once_t film_library_once = PTHREAD_ONCE_INIT;
static const char *film_library_missing;

static void film_library_look(void)
{
	film_library_missing = film_library_load();
}

/* NULL when the library is loaded, or what to tell the player. */
static const char *film_library_ready(void)
{
	pthread_once(&film_library_once, film_library_look);
	return film_library_missing;
}

/* ---- one decoder ---- */

struct film_decoder {
	void *context;
	struct library_packet *packet;
	struct library_frame *frame;
};

static void film_decoder_close(struct film_decoder *decoder)
{
	if (decoder->context)
		film_library.free_context(&decoder->context);
	if (decoder->packet)
		film_library.free_packet(&decoder->packet);
	if (decoder->frame)
		film_library.free_frame(&decoder->frame);
}

/* Allocates the decoder and sets its common parameters, with the settings bytes in low-byte-first order.
   Returns 1 on success. The caller sets the picture or sound options and opens *codec.
   Even on failure the caller closes the decoder. */
static int film_decoder_init(struct film_decoder *decoder, const char *name, uint32_t tag, uint32_t settings,
	const struct library_codec **codec)
{
	struct library_parameters *parameters = film_library.allocate_parameters();
	int good = 0;
	memset(decoder, 0, sizeof(*decoder));
	*codec = film_library.find(name);
	if (*codec && parameters && (parameters->settings = film_library.memory(4 + library_padding)) != NULL) {
		parameters->type = (*codec)->type;
		parameters->id = (*codec)->id;
		parameters->tag = tag;
		parameters->settings[0] = (uint8_t)settings;
		parameters->settings[1] = (uint8_t)(settings >> 8);
		parameters->settings[2] = (uint8_t)(settings >> 16);
		parameters->settings[3] = (uint8_t)(settings >> 24);
		parameters->settings_bytes = 4;
		decoder->context = film_library.allocate_context(*codec);
		decoder->packet = film_library.allocate_packet();
		decoder->frame = film_library.allocate_frame();
		good = decoder->context && decoder->packet && decoder->frame &&
			film_library.apply_parameters(decoder->context, parameters) >= 0;
	}
	if (parameters)
		film_library.free_parameters(&parameters);
	return good;
}

/* Opens the picture decoder and returns 1 on success. On failure, closes it and returns 0. */
static int film_picture_open(struct film_decoder *decoder, uint32_t tag, uint32_t flags,
	unsigned width, unsigned height)
{
	const struct library_codec *codec;
	char size[32];
	snprintf(size, sizeof(size), "%ux%u", width, height);
	if (film_decoder_init(decoder, film_picture_name, tag, flags, &codec) &&
		film_library.set_text(decoder->context, "video_size", size, 0) >= 0 &&
		film_library.set_number(decoder->context, "threads", 1, 0) >= 0 &&
		film_library.open(decoder->context, codec, NULL) >= 0)
		return 1;
	film_decoder_close(decoder);
	return 0;
}

/* One decoded picture: a plane of brightness and two planes of color differences, and for each plane the bytes from
   one row to the next. The library owns the planes until the next decode. */
struct film_picture {
	const uint8_t *plane[3];
	int stored_row_length[3];
};

/* What came of handing one packet to a decoder, as film_send_packet returns it.
   An oversized packet or a failed allocation gives packet_unavailable
   and ends decoding for that stream. If the decoder rejects a packet,
   pictures stop, but the sound feeder substitutes silence and continues. */
enum film_packet_result { packet_unavailable, packet_rejected, packet_sent };

static enum film_packet_result film_send_packet(struct film_decoder *decoder, const uint8_t *data, unsigned bytes)
{
	if (bytes > 0x7fffffff - library_padding || film_library.new_packet(decoder->packet, (int)bytes) < 0)
		return packet_unavailable;
	memcpy(decoder->packet->data, data, bytes);
	int result = film_library.send(decoder->context, decoder->packet);
	film_library.unref_packet(decoder->packet);
	return result < 0 ? packet_rejected : packet_sent;
}

/* Decodes one picture and returns 1 with its three color planes in *picture.
   The library owns the planes until the next decode.
   Returns 0 if decoding fails, the dimensions differ from those requested,
   the pixel format is unsupported or a plane is missing or too narrow. */
static int film_picture_decode(struct film_decoder *decoder, const uint8_t *bytes, unsigned count, unsigned width,
	unsigned height, struct film_picture *picture)
{
	const struct library_frame *frame = decoder->frame;
	int i;
	if (!count || film_send_packet(decoder, bytes, count) != packet_sent ||
		film_library.receive(decoder->context, decoder->frame) < 0)
		return 0;
	if (frame->width != (int)width || frame->height != (int)height ||
		(frame->kind != kind_yuv420 && frame->kind != kind_yuva420))
		return 0;
	for (i = 0; i < 3; ++i) {
		/* Round the chroma width up for odd picture widths. */
		int needed = i ? (int)((width + 1) / 2) : (int)width;
		if (!frame->data[i] || frame->line[i] < needed)
			return 0;
		picture->plane[i] = frame->data[i];
		picture->stored_row_length[i] = frame->line[i];
	}
	return 1;
}

/* Opens the sound decoder for the film's track and returns 1 on success.
   On failure, closes the decoder and returns 0.
   The sound decoder reads the film signature from its settings bytes
   to learn how the packets are laid out. */
static int film_sound_open(struct film_decoder *decoder, uint32_t tag, unsigned rate, unsigned channels, int cosine)
{
	const struct library_codec *codec;
	if (film_decoder_init(decoder, film_sound_names[cosine != 0], 0, tag, &codec) &&
		film_library.set_number(decoder->context, "ar", rate, 0) >= 0 &&
		/* the channels by name, or in the older versions by number */
		(film_library.set_text(decoder->context, "ch_layout", channels == 2 ? "stereo" : "mono", 0) >= 0 ||
		film_library.set_number(decoder->context, "ac", channels, 0) >= 0) &&
		film_library.open(decoder->context, codec, NULL) >= 0)
		return 1;
	film_decoder_close(decoder);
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
	case kind_s16: return ((const int16_t *)sound->data[0])[channels * i + channel];
	case kind_s16_planar: return ((const int16_t *)sound->planes[channel])[i];
	case kind_float: return film_sample(((const float *)sound->data[0])[channels * i + channel]);
	case kind_float_planar: return film_sample(((const float *)sound->planes[channel])[i]);
	}
	return 0;
}

/* The callback receives interleaved 16-bit samples. Return 0 to stop decoding. */
typedef int (*film_sound_taker)(void *context, const int16_t *samples, unsigned frames);

/* Decodes one sound packet and passes at most remaining frames to take.
   film_file_sound has checked that the packet includes its decoded size word.
   Returns 1 if decoding can continue or 0 to end the sound.
   A rejected packet returns 1 with no samples so the caller can supply silence. */
static int film_sound_decode(struct film_decoder *decoder, const uint8_t *packet, unsigned bytes, unsigned channels,
	unsigned remaining, film_sound_taker take, void *context)
{
	enum { batch_frames = 512 };
	int16_t samples[batch_frames * 2];
	enum film_packet_result result = film_send_packet(decoder, packet, bytes);
	if (result != packet_sent)
		return result == packet_rejected;
	while (film_library.receive(decoder->context, decoder->frame) >= 0) {
		unsigned count = decoder->frame->samples > 0 ? (unsigned)decoder->frame->samples : 0, at = 0;
		if (count > remaining)
			count = remaining;
		remaining -= count;
		while (at < count) {
			unsigned batch = count - at < batch_frames ? count - at : batch_frames, i;
			for (i = 0; i < batch; ++i) {
				samples[i * channels] = film_sound_sample(decoder->frame, channels, 0, at + i);
				if (channels == 2)
					samples[i * 2 + 1] = film_sound_sample(decoder->frame, channels, 1, at + i);
			}
			if (!take(context, samples, batch))
				return 0;
			at += batch;
		}
	}
	return 1;
}

#endif
