/* port: the sound headset's device on a POSIX desktop: the last four calls
   of voice_sound.h, on the desktop's sound server (voice_sound.c has the headset
   itself, and voice_sound_windows.c is this file's twin for Windows). The
   server is reached through its simple client library, loaded at run time as
   port/sound's output is, so the port needs nothing of it to build or to run
   without. PORT_ONLINE_HEADSET_LIBRARY names another library with the same
   calls to load in its place (a test's). Host code. */

#if defined(PORT_ONLINE_NATIVE) && !defined(_WIN32)

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../runtime/host_settings.h"
#include "online_host.h"
#include "voice_codec.h"
#include "voice_sound.h"

#define BLOCK PORT_VOICE_CODEC_SAMPLES
#define BLOCK_MILLISECONDS PORT_VOICE_FRAME_MILLISECONDS

/* the library's public interface: its numbers for signed 16-bit
   little-endian samples and the two directions, and its structures */
enum { server_play = 1, server_record = 2, server_s16le = 3 };
struct server_format { int format; uint32_t rate; uint8_t channels; };
struct server_buffer { uint32_t most, lead, before, least, piece; };
struct pa_simple;

static void *port_voice_library;
static struct pa_simple *(*server_new)(const char *, const char *, int, const char *, const char *,
	const struct server_format *, const void *, const struct server_buffer *, int *);
static void (*server_free)(struct pa_simple *);
static int (*server_read)(struct pa_simple *, void *, size_t, int *);
static int (*server_write)(struct pa_simple *, const void *, size_t, int *);

static int server_library(void)
{
	const char *name = port_setting("PORT_ONLINE_HEADSET_LIBRARY");
	void *found[4];
	if (port_voice_library)
		return 1;
	port_voice_library = dlopen(name ? name : "libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
	if (!port_voice_library)
		return 0;
	found[0] = dlsym(port_voice_library, "pa_simple_new");
	found[1] = dlsym(port_voice_library, "pa_simple_free");
	found[2] = dlsym(port_voice_library, "pa_simple_read");
	found[3] = dlsym(port_voice_library, "pa_simple_write");
	if (found[0] && found[1] && found[2] && found[3])
	{
		/* bytes, since C has no conversion from an object's pointer to a
		   function's */
		memcpy(&server_new, &found[0], sizeof(server_new));
		memcpy(&server_free, &found[1], sizeof(server_free));
		memcpy(&server_read, &found[2], sizeof(server_read));
		memcpy(&server_write, &found[3], sizeof(server_write));
		return 1;
	}
	dlclose(port_voice_library);
	port_voice_library = NULL;
	return 0;
}

/* A device is the library's stream. The headset's own thread asks for it, the
   first time too: a server that does not answer, or a wireless headset that
   changes over to its microphone, holds an open up for seconds or for ever,
   and the game's thread must not wait for that. A stream ends for good when
   the sound server does (it is started anew, or the user signs out of it), so
   one that failed is let go and asked for again every DEVICE_AGAIN blocks */
#define DEVICE_AGAIN (2000 / BLOCK_MILLISECONDS)

struct port_voice_device
{
	struct pa_simple *stream;
	int record;
	int tried;                   /* a stream has been asked for */
	int waited;                  /* blocks without a stream since the last try */
	int told;                    /* port_voice_device_tell's */
	const char *what;
};

static struct pa_simple *device_stream(const struct port_voice_device *device)
{
	const struct server_format format = { server_s16le, PORT_VOICE_CODEC_RATE, 1 };
	/* 60 ms ahead to play, 20 ms a piece to record */
	const struct server_buffer buffer = { (uint32_t)-1, BLOCK * 2 * 3, (uint32_t)-1, (uint32_t)-1, BLOCK * 2 };
	return server_new(NULL, "Halo 2", device->record ? server_record : server_play, NULL, device->what, &format,
		NULL, &buffer, NULL);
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

/* 1 with a stream; 0 after a block's time without one */
static int device_ready(struct port_voice_device *device)
{
	const struct timespec block = { 0, BLOCK_MILLISECONDS * 1000000L };
	if (!device->stream && (!device->tried || ++device->waited >= DEVICE_AGAIN))
	{
		int first = !device->tried;
		device->tried = 1;
		device->waited = 0;
		device->stream = device_stream(device);
		if (first && !device->stream)
			port_voice_device_tell(device->record, port_voice_device_missing, &device->told);
		else if (!first && device->stream)
			port_voice_device_tell(device->record, port_voice_device_back, &device->told);
	}
	if (device->stream)
		return 1;
	nanosleep(&block, NULL);
	return 0;
}

static void device_failed(struct port_voice_device *device)
{
	server_free(device->stream);
	device->stream = NULL;
	device->waited = 0;
	port_voice_device_tell(device->record, port_voice_device_lost, &device->told);
}

int port_voice_device_read(struct port_voice_device *device, short *samples, int count)
{
	if (device_ready(device))
	{
		if (server_read(device->stream, samples, (size_t)count * sizeof(*samples), NULL) >= 0)
			return 0;
		device_failed(device);
	}
	port_voice_quiet_room(samples, count);
	return 0;
}

int port_voice_device_write(struct port_voice_device *device, const short *samples, int count)
{
	if (device_ready(device) && server_write(device->stream, samples, (size_t)count * sizeof(*samples), NULL) < 0)
		device_failed(device);
	return 0;
}

void port_voice_device_close(struct port_voice_device *device)
{
	if (device->stream)
		server_free(device->stream);
	free(device);
}

#else

/* an empty file is not valid C */
typedef int port_voice_sound_not_posix;

#endif
