/* port: the sound headset's microphone and earpiece on a POSIX desktop
   (voice_sound.h, "the host's own sound"): two streams of the desktop's sound
   server. voice_sound.c has the headset itself, and voice_sound_windows.c does
   the same for Windows. Each device opens its own connection with the same
   code as the game's sound output (port/sound/pulse_server.h). The port loads
   the library at run time so it can build and run without it. Host code. */

#if defined(PORT_ONLINE_NATIVE) && !defined(_WIN32)

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../runtime/host_settings.h"
#include "../sound/pulse_server.h"
#include "online_host.h"
#include "voice_codec.h"
#include "voice_sound.h"

#define BLOCK PORT_VOICE_CODEC_SAMPLES
#define BLOCK_MILLISECONDS PORT_VOICE_FRAME_MILLISECONDS

/* the calls that only a recording makes: a stream gives its samples in pieces of
   the server's own size, and each piece stays until it is dropped */
static struct
{
	int (*connect)(struct pa_stream *, const char *device, const struct pulse_buffer *, int flags);
	int (*peek)(struct pa_stream *, const void **piece, size_t *bytes);
	int (*drop)(struct pa_stream *);
} recording;

static int server_library(void)
{
	static const struct sound_library_call calls[] = {
		{ &recording.connect, "pa_stream_connect_record" },
		{ &recording.peek, "pa_stream_peek" },
		{ &recording.drop, "pa_stream_drop" },
	};
	static void *library;
	const char *name = port_setting("PORT_ONLINE_HEADSET_LIBRARY");
	if (library)
		return 1;
	library = dlopen(name ? name : PULSE_LIBRARY, RTLD_NOW | RTLD_LOCAL);
	if (!library)
		return 0;
	if (pulse_look_up_common(library) && sound_load_calls(library, calls, sizeof(calls) / sizeof(calls[0])))
		return 1;
	dlclose(library);
	library = NULL;
	return 0;
}

/* A device is a stream of the library's. The headset's own thread asks for it,
   the first time too: a server that does not answer, or a wireless headset that
   changes over to its microphone, holds an open up for seconds, and
   the game's thread must not wait for that. A stream ends for good when the sound
   server is started anew. So one that failed is let go, and another is asked for
   every DEVICE_AGAIN blocks.

   A server can also stand still: it keeps its connections and says nothing any more.
   It counts as failed after SERVER_PATIENCE, as a device of Windows does whose next
   block is not done in that time (voice_sound_windows.c). While the stream opens
   and until the first block succeeds, each wait for server activity allows
   OPENING_PATIENCE:
   a wireless headset takes seconds over it, and a stream that is let go meanwhile
   would send it back to where it was */
#define DEVICE_AGAIN (2000 / BLOCK_MILLISECONDS)
#define SERVER_PATIENCE 2000   /* milliseconds */
#define OPENING_PATIENCE 10000

struct port_voice_device
{
	struct pulse_server server;  /* with a stream, or empty */
	const char *piece;           /* a recording's: what is left of the piece at hand */
	size_t piece_left;
	int record;
	int tried;                   /* a stream has been asked for */
	int waited;                  /* blocks without a stream since the last try */
	int told;                    /* port_voice_device_tell's */
	const char *what;
};

/* asks for a stream that plays or records; the server stays empty without one */
static void device_connect(struct port_voice_device *device)
{
	const struct pulse_spec format = { pulse_s16le, PORT_VOICE_CODEC_RATE, 1 };
	/* In bytes, two for each sample: 60 ms ahead to play, 20 ms a piece to
	   record. ~0u leaves a field to the server. */
	const struct pulse_buffer buffer = { ~0u, BLOCK * 2 * 3, ~0u, ~0u, BLOCK * 2 };
	struct pulse_server *server = &device->server;
	int asked = -1;
	device->piece_left = 0;
	server->patience_ms = SERVER_PATIENCE;
	if (pulse_reach(server))
		server->stream = pulse.stream_new(server->connection, device->what, &format, NULL);
	if (server->stream)
		asked = device->record ? recording.connect(server->stream, NULL, &buffer, pulse_adjust_latency) :
			pulse.stream_play(server->stream, NULL, &buffer, pulse_adjust_latency, NULL, NULL);
	server->patience_ms = OPENING_PATIENCE;
	if (asked < 0 || !pulse_await_stream(server))
		pulse_leave(server);
}

struct port_voice_device *port_voice_device_open(int record, const char *what)
{
	struct port_voice_device *device;
	if (!server_library() || !(device = (struct port_voice_device *)calloc(1, sizeof(*device))))
		return NULL;
	device->record = record;
	device->what = what;
	return device;
}

/* Makes sure that the device has a stream. Without one it asks for one, the
   first time at once and then every DEVICE_AGAIN blocks, and tells the player
   what came of it. Returns 1 with a stream. Returns 0 without one, after
   waiting for a block's time. */
static int device_ready(struct port_voice_device *device)
{
	const struct timespec block = { 0, BLOCK_MILLISECONDS * 1000000L };
	if (!device->server.stream && (!device->tried || ++device->waited >= DEVICE_AGAIN))
	{
		int first = !device->tried;
		device->tried = 1;
		device->waited = 0;
		device_connect(device);
		if (first && !device->server.stream)
			port_voice_device_tell(device->record, port_voice_device_missing, &device->told);
		else if (!first && device->server.stream)
			port_voice_device_tell(device->record, port_voice_device_back, &device->told);
	}
	if (device->server.stream)
		return 1;
	nanosleep(&block, NULL);
	return 0;
}

static void device_failed(struct port_voice_device *device)
{
	pulse_leave(&device->server);
	device->waited = 0;
	port_voice_device_tell(device->record, port_voice_device_lost, &device->told);
}

/* Fills samples with bytes bytes from the microphone. Waits for enough
   input and returns 1 when the buffer is full. Skips gaps where the
   server reports a piece with no samples. Returns 0 if the stream ends,
   the server stops responding or the read fails. */
static int device_hear(struct port_voice_device *device, void *samples, size_t bytes)
{
	struct pa_stream *stream = device->server.stream;
	char *next = (char *)samples;
	while (bytes)
	{
		const void *piece;
		size_t part = device->piece_left < bytes ? device->piece_left : bytes;
		if (part)
		{
			memcpy(next, device->piece, part);
			next += part;
			bytes -= part;
			device->piece += part;
			device->piece_left -= part;
			if (!device->piece_left)
				recording.drop(stream);
			continue;
		}
		if (recording.peek(stream, &piece, &part) < 0)
			return 0;
		if (piece)
		{
			device->piece = (const char *)piece;
			device->piece_left = part;
		}
		else if (part)
			recording.drop(stream);
		else if (pulse_wait(&device->server) < 0)
			return 0;
	}
	device->server.patience_ms = SERVER_PATIENCE;
	return 1;
}

/* Sends the samples to the sound server for playback. Waits for room
   and returns 1 when the library accepts all the bytes and finishes
   processing pending events. Returns 0 if the stream ends, the server
   stops responding or the write fails. */
static int device_say(struct port_voice_device *device, const void *samples, size_t bytes)
{
	struct pulse_server *server = &device->server;
	if (!pulse_write(server, samples, bytes) || !pulse_send(server))
		return 0;
	server->patience_ms = SERVER_PATIENCE;
	return 1;
}

int port_voice_device_read(struct port_voice_device *device, short *samples, int count)
{
	if (device_ready(device))
	{
		if (device_hear(device, samples, (size_t)count * sizeof(*samples)))
			return 0;
		device_failed(device);
	}
	port_voice_quiet_room(samples, count);
	return 0;
}

int port_voice_device_write(struct port_voice_device *device, const short *samples, int count)
{
	if (device_ready(device) && !device_say(device, samples, (size_t)count * sizeof(*samples)))
		device_failed(device);
	return 0;
}

void port_voice_device_close(struct port_voice_device *device)
{
	pulse_leave(&device->server);
	free(device);
}

#else

/* an empty file is not valid C */
typedef int port_voice_sound_not_posix;

#endif
