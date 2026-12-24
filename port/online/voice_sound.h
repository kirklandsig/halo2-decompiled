/* port: the sound headset (voice_sound.c), the one that captures and plays
   sound, behind online_host.c's headset calls; online_host.h says which
   settings turn it on. Host code; only online_host.c uses it, and the
   file with a host's sound devices defines the last four calls. */
#ifndef PORT_ONLINE_VOICE_SOUND_H
#define PORT_ONLINE_VOICE_SOUND_H

#ifdef PORT_ONLINE_NATIVE

/* opens what the two settings name, or closes what they no longer do:
   1 when the headsets are sound ones, 0 when they are the scripted ones */
int port_voice_sound_settings(void);

/* the microphone's next frame, if there is one to send: 1 with the
   PORT_VOICE_HEADSET_SIZE bytes filled, 0 with none. talking: the port's
   push to talk (a microphone that is a file speaks only then). mask: the
   voice mask of the player who speaks, its pitch and its whisper
   (voice_codec.h); both less than 0, or NULL: the voice as it is. Also keeps
   an earpiece that is a file going, so it is called all the time */
int port_voice_sound_capture(int talking, const float *mask, unsigned char *frame);

/* a frame for the earpiece from a talker (an ear of online_host.c's:
   the game's talkers 0 to 15, then the ports' voice mail); frame NULL: the
   talker's next frame was lost */
void port_voice_sound_play(unsigned int ear, const unsigned char *frame);

/* the milliseconds of sound the earpiece still has to play from an ear's
   talk, or -1 when no talk of it is playing */
int port_voice_sound_left(unsigned int ear);

/* ---- the host's own sound, for voice_sound.c: a device of 16-bit
   samples, one channel, 8,000 a second. Each kind of host has its own:
   the sound server of a POSIX desktop (in voice_sound.c), the wave
   devices of Windows (voice_sound_windows.c) ---- */

struct port_voice_device;

/* the host's default microphone (record 1) or its default output (0),
   under a name for the host's own lists; NULL when the host has none
   (on Windows only when it has no library for them: a device that is
   missing, or goes away, is looked for again while the headset is on, and
   the read and the write then keep their pace without one).
   The setting PORT_ONLINE_HEADSET_LIBRARY names the library to reach
   them through, in place of the host's usual one (for tests) */
struct port_voice_device *port_voice_device_open(int record, const char *what);
/* the next count samples of the microphone (a block: 160); waits for
   them. 0, or -1 when the device gives no more */
int port_voice_device_read(struct port_voice_device *device, short *samples, int count);
/* count samples to play (a block); waits while the device still has
   about 60 ms to play. 0, or -1 when the device takes no more */
int port_voice_device_write(struct port_voice_device *device, const short *samples, int count);
void port_voice_device_close(struct port_voice_device *device);

#endif

#endif
