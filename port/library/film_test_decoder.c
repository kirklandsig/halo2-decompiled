/* Stands in for FFmpeg's two libraries in the tests that play a film in the app's own library.
   Those tests run 64-bit ARM programs in an emulator. The Linux test supplies its own pair of libraries.
   The Android test links the decoder into a static program.
   Each picture comes out grey. The sound has the length that its packet names, with a tone of its own on each side:
   441 Hz on the left, and 220.5 Hz at half the amplitude on the right.
   port/compat/not_x86/film_in_app.py looks for them.
   Built as two shared libraries it is found by name. Linked into a program with Android's C library,
   which loads none, it answers dlopen and dlsym itself (PORT_TEST_FILM_LINKED). */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
/* Of the player's headers this file uses film_word, the library's records and the list of its calls. */
#pragma clang diagnostic ignored "-Wunused-function"
#include "film_file.h"
#include "movie_decoder.h"

enum { picture_codec = 1, cosine_codec, real_codec };
enum { grey = 128 };
/* The tones are square waves at 44100 frames a second. A half period is counted in frames.
   Each amplitude is the peak value of a signed 16-bit sample. */
enum { film_test_rate = 44100, left_hz = 441 };
enum { left_half_period = film_test_rate / (2 * left_hz), right_half_period = 2 * left_half_period };
enum { left_amplitude = 8000, right_amplitude = left_amplitude / 2 };

static const struct library_codec codecs[] = {
	{film_picture_name, "stand-in", 0, picture_codec},
	{"binkaudio_dct", "stand-in", 1, cosine_codec},
	{"binkaudio_rdft", "stand-in", 1, real_codec}
};

struct context {
	int codec, channels, width, height;
	int waiting;           /* a packet was sent and its frame not taken yet */
	unsigned frames;       /* the sound of that packet */
	unsigned total_frames; /* the sound of all packets so far, which the tones go on from */
	uint8_t *plane;
	int16_t *samples;
};

const struct library_codec *avcodec_find_decoder_by_name(const char *name)
{
	for (unsigned i = 0; i < sizeof(codecs) / sizeof(codecs[0]); i++)
		if (!strcmp(codecs[i].name, name))
			return &codecs[i];
	return NULL;
}

void *avcodec_alloc_context3(const struct library_codec *codec)
{
	struct context *context = calloc(1, sizeof(*context));
	context->codec = codec->id;
	return context;
}

void avcodec_flush_buffers(void *given)
{
	((struct context *)given)->waiting = 0;
}

void avcodec_free_context(void **given)
{
	struct context *context = *given;
	free(context->plane);
	free(context->samples);
	free(context);
	*given = NULL;
}

struct library_parameters *avcodec_parameters_alloc(void) { return calloc(1, sizeof(struct library_parameters)); }

void avcodec_parameters_free(struct library_parameters **parameters)
{
	free((*parameters)->settings);
	free(*parameters);
	*parameters = NULL;
}

int avcodec_parameters_to_context(void *context, const struct library_parameters *parameters)
{
	return ((struct context *)context)->codec == parameters->id ? 0 : -1;
}

int av_opt_set_int(void *context, const char *name, int64_t value, int flags)
{
	(void)context;
	(void)flags;
	return (!strcmp(name, "threads") && value == 1) || (!strcmp(name, "ar") && value == film_test_rate) ? 0 : -1;
}

/* Takes the picture's size and the sound's channels, which the player gives as text. */
int av_opt_set(void *given, const char *name, const char *value, int flags)
{
	struct context *context = given;
	(void)flags;
	if (!strcmp(name, "video_size"))
		return sscanf(value, "%dx%d", &context->width, &context->height) == 2 ? 0 : -1;
	context->channels = !strcmp(value, "stereo") ? 2 : 1;
	return strcmp(name, "ch_layout") ? -1 : 0;
}

int avcodec_open2(void *given, const struct library_codec *codec, void **options)
{
	struct context *context = given;
	(void)options;
	if (context->codec != codec->id)
		return -1;
	if (codec->id == picture_codec) {
		context->plane = malloc((size_t)context->width * context->height);
		memset(context->plane, grey, (size_t)context->width * context->height);
	}
	return 0;
}

struct library_packet *av_packet_alloc(void) { return calloc(1, sizeof(struct library_packet)); }

int av_new_packet(struct library_packet *packet, int bytes)
{
	packet->data = calloc(1, (size_t)bytes + library_padding);
	packet->size = bytes;
	return packet->data ? 0 : -1;
}

void av_packet_unref(struct library_packet *packet)
{
	free(packet->data);
	packet->data = NULL;
}

void av_packet_free(struct library_packet **packet)
{
	av_packet_unref(*packet);
	free(*packet);
	*packet = NULL;
}

/* Makes the sound of a packet. Its first word is the length of its samples in bytes. */
static void make_tones(struct context *context, const uint8_t *data)
{
	uint32_t bytes = film_word(data);
	context->frames = bytes / (2 * context->channels);
	context->samples = realloc(context->samples, bytes);
	for (unsigned i = 0; i < context->frames; i++, context->total_frames++) {
		int16_t *frame = context->samples + i * context->channels;
		frame[0] = context->total_frames / left_half_period % 2 ? -left_amplitude : left_amplitude;
		if (context->channels == 2)
			frame[1] = context->total_frames / right_half_period % 2 ? -right_amplitude : right_amplitude;
	}
}

int avcodec_send_packet(void *given, const struct library_packet *packet)
{
	struct context *context = given;
	if (context->codec != picture_codec)
		make_tones(context, packet->data);
	context->waiting = 1;
	return 0;
}

struct library_frame *av_frame_alloc(void) { return calloc(1, sizeof(struct library_frame)); }

void av_frame_free(struct library_frame **frame)
{
	free(*frame);
	*frame = NULL;
}

int avcodec_receive_frame(void *given, struct library_frame *frame)
{
	struct context *context = given;
	if (!context->waiting)
		return -1;
	context->waiting = 0;
	memset(frame, 0, sizeof(*frame));
	if (context->codec == picture_codec) {
		for (int i = 0; i < 3; i++) {
			frame->data[i] = context->plane;
			frame->line[i] = i ? (context->width + 1) / 2 : context->width;
		}
		frame->width = context->width;
		frame->height = context->height;
		frame->kind = kind_yuv420;
	} else {
		frame->data[0] = (uint8_t *)context->samples;
		frame->samples = (int)context->frames;
		frame->kind = kind_s16;
	}
	return 0;
}

void *av_mallocz(size_t bytes) { return calloc(1, bytes); }
void av_log_set_level(int level) { (void)level; }

#ifdef PORT_TEST_FILM_LINKED
#define LINKED_CALL(field, name) {#name, (void *)name},
static const struct { const char *name; void *call; } linked[] = {FILM_LIBRARY_CALLS(LINKED_CALL)};

/* Answers for the app's decoder alone, by the name that the app asks for. */
void *dlopen(const char *name, int flags)
{
	(void)flags;
	return name && !strcmp(name, "libavcodec.so") ? (void *)linked : NULL;
}

void *dlsym(void *library, const char *name)
{
	if (library == (void *)linked)
		for (unsigned i = 0; i < sizeof(linked) / sizeof(linked[0]); i++)
			if (!strcmp(linked[i].name, name))
				return linked[i].call;
	return NULL;
}

int dlclose(void *library)
{
	(void)library;
	return 0;
}
#endif
