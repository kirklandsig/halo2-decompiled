/* port/runtime/host_wave.h: the system's wave calls (the multimedia
   library's waveIn and waveOut calls), loaded at run time once for the
   whole program, for the port's host code on Windows: the sound device's
   output (port/sound) and the voice headset's microphone and speaker
   (port/online). Built only for Windows (host_windows.c); plain C, no
   platform type, the C calling convention for the loader and the system's
   standard calls for the wave calls themselves.

   The library is loaded by its file name (NULL or "" for the system's,
   winmm.dll), so a test can name a stand-in with the same calls; each
   name is loaded once and kept until the program ends (a device's own
   thread may still be in the library after its last close, so it is
   never unloaded). Every call is looked up on its own: a stand-in with
   only the output calls gives those, and the table says which set is
   whole. The table is the loader's and never changes once given.

   The forms below are what the two callers pass (their own files say
   where each field comes from): a sound's form (the plain kind, 1), a
   block of sound as the library takes it (32 bytes), the block's flags
   and the default device. The output's pause and restart (the sound
   output holds a new device still until its blocks are in) and its
   playback position are outside the output's set. */
#ifndef PORT_HOST_WAVE_H
#define PORT_HOST_WAVE_H

#include <stdint.h>

#include "host_paths.h" /* PORT_HOST_CALL */

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_WAVE_CALL __stdcall

/* a sound's form: its kind (1, plain samples), the channels, the rate, the
   bytes a second, the bytes of one sample of every channel, the bits, and
   the bytes of more description that follow (0) */
struct port_wave_format
{
	unsigned short kind, channels;
	unsigned long rate, bytes_a_second;
	unsigned short step, bits, more;
};

/* a block of sound: its data and length, the bytes recorded into it, a
   word for its owner, its flags, a loop count, and two words the system
   keeps */
struct port_wave_block
{
	char *data;
	unsigned long length, recorded;
	uintptr_t user;
	unsigned long flags, loops;
	struct port_wave_block *next;
	uintptr_t unused;
};

/* The playback position. Other units can take both words after kind. */
struct port_wave_position
{
	unsigned long kind, samples, unused;
};

#define PORT_WAVE_SAMPLES 2                 /* position in sample frames */
#define PORT_WAVE_PLAIN 1                   /* the plain kind of sound */
#define PORT_WAVE_DONE 0x1                  /* the system is done with the block */
#define PORT_WAVE_PREPARED 0x2
#define PORT_WAVE_OUT 0x10                  /* the system has the block */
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
	/* Outside the output's set. A library without these still has a
	   whole output. */
	unsigned int (PORT_WAVE_CALL *out_pause)(void *device);
	unsigned int (PORT_WAVE_CALL *out_restart)(void *device);
	unsigned int (PORT_WAVE_CALL *out_position)(void *device, struct port_wave_position *position, unsigned int size);
};

/* The library's calls: the table, or NULL when the library cannot be
   loaded (nothing is said: a caller with a fallback goes on to it). Any
   thread may call it; the first call for a name loads the library, and a
   name that failed is tried again at the next call. At most
   PORT_WAVE_LIBRARIES names are kept; a call for one more gives NULL. */
#define PORT_WAVE_LIBRARIES 4
const struct port_wave_calls *PORT_HOST_CALL port_host_wave_calls(const char *library);

#ifdef __cplusplus
}
#endif

#endif
