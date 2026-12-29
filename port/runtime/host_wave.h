/* port/runtime/host_wave.h: Windows audio input and output through the
   multimedia library's waveIn and waveOut calls. The game's sound output,
   the voice headset and the PC check share the loader in host_windows.c.

   The loader uses the C calling convention. The wave calls use __stdcall.
   Each library stays loaded until the program ends because a device
   thread may still be running its code after the device closes.
   The loader owns the table and never changes it once returned. */
#ifndef PORT_HOST_WAVE_H
#define PORT_HOST_WAVE_H

#include <stdint.h>

#include "host_paths.h" /* PORT_HOST_CALL */

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_WAVE_CALL __stdcall

/* Audio format. kind is the encoding. rate counts sample frames per second,
   step counts bytes per frame across all channels, and bits counts bits per
   sample. more counts the bytes that follow the first 18 bytes.
   Plain samples use kind 1 (PORT_WAVE_PLAIN), and more is 0. Six-channel
   output uses kind 0xfffe, and more is 22 (output_windows.c). */
struct port_wave_format
{
	unsigned short kind, channels;
	unsigned long rate, bytes_a_second;
	unsigned short step, bits, more;
};

/* a block of sound: its data and length, the bytes recorded into it, a
   word for its owner, its flags, a loop count, and two words the system
   keeps. The Windows wave calls expect a 32-byte block in a 32-bit program. */
struct port_wave_block
{
	char *data;
	unsigned long length, recorded;
	uintptr_t user;
	unsigned long flags, loops;
	struct port_wave_block *next;
	uintptr_t unused;
};

/* The playback position. kind is its unit. The caller asks for one, such as
   PORT_WAVE_SAMPLES, and has to look at kind again afterward, since the system
   may answer in another. Other units can take both words after kind. */
struct port_wave_position
{
	unsigned long kind, samples, unused;
};

#define PORT_WAVE_SAMPLES 2                 /* position in sample frames */
#define PORT_WAVE_PLAIN 1                   /* the plain kind of sound */
#define PORT_WAVE_DONE 0x1                  /* the system is done with the block */
#define PORT_WAVE_PREPARED 0x2
#define PORT_WAVE_IN_QUEUE 0x10             /* the system has the block */
#define PORT_WAVE_DEFAULT_DEVICE 0xffffffffu

/* the calls, each NULL when the library lacks it; each returns 0 when it
   did what was asked. open's last three: a notice (a function, an event
   or a thread, by the flags), a word given back with it, and the flags */
struct port_wave_calls
{
	unsigned int (PORT_WAVE_CALL *in_open)(void **device, unsigned int which, const struct port_wave_format *format,
		uintptr_t notice, uintptr_t word, unsigned long flags);
	unsigned int (PORT_WAVE_CALL *in_prepare)(void *device, struct port_wave_block *block, unsigned int size);
	unsigned int (PORT_WAVE_CALL *in_add)(void *device, struct port_wave_block *block, unsigned int size);
	unsigned int (PORT_WAVE_CALL *in_start)(void *device);
	unsigned int (PORT_WAVE_CALL *in_reset)(void *device);
	unsigned int (PORT_WAVE_CALL *in_unprepare)(void *device, struct port_wave_block *block, unsigned int size);
	unsigned int (PORT_WAVE_CALL *in_close)(void *device);
	unsigned int (PORT_WAVE_CALL *out_open)(void **device, unsigned int which, const struct port_wave_format *format,
		uintptr_t notice, uintptr_t word, unsigned long flags);
	unsigned int (PORT_WAVE_CALL *out_prepare)(void *device, struct port_wave_block *block, unsigned int size);
	unsigned int (PORT_WAVE_CALL *out_write)(void *device, struct port_wave_block *block, unsigned int size);
	unsigned int (PORT_WAVE_CALL *out_reset)(void *device);
	unsigned int (PORT_WAVE_CALL *out_unprepare)(void *device, struct port_wave_block *block, unsigned int size);
	unsigned int (PORT_WAVE_CALL *out_close)(void *device);
	/* 1 when every call of the set was found */
	int input, output;
	/* These three calls do not affect the output flag. The game's sound
	   output also needs pause and restart to queue its first blocks.
	   It uses the playback position when available. */
	unsigned int (PORT_WAVE_CALL *out_pause)(void *device);
	unsigned int (PORT_WAVE_CALL *out_restart)(void *device);
	unsigned int (PORT_WAVE_CALL *out_position)(void *device, struct port_wave_position *position, unsigned int size);
};

/* Return the table for this library name. NULL and "" select winmm.dll.
   Tests can name a stand-in. Missing calls have NULL entries.
   Any thread can call the loader. It keeps one table per name, up to
   PORT_WAVE_LIBRARIES. It returns NULL without a message if the name is
   too long, the table is full for a new name, or loading fails.
   A failed load is retried on the next request. */
#define PORT_WAVE_LIBRARIES 4
const struct port_wave_calls *PORT_HOST_CALL port_host_wave_calls(const char *library);

#ifdef __cplusplus
}
#endif

#endif
