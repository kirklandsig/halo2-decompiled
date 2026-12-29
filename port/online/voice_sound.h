/* port: the sound headset (voice_sound.c), the one that captures and plays
   sound: what voice_headset.c calls, and below that the host's own sound
   devices, which each kind of host has in a file of its own. online_host.h says
   which settings turn the headset on. Host code. */
#ifndef PORT_ONLINE_VOICE_SOUND_H
#define PORT_ONLINE_VOICE_SOUND_H

#ifdef PORT_ONLINE_NATIVE

/* Applies the microphone and earpiece settings. Returns 1 if either is set,
   even if the device or file fails to open. Returns 0 for scripted headsets.
   A change to either setting reopens both and starts the earpiece file over. */
int port_voice_sound_settings(void);

/* Returns 1 and fills frame with PORT_VOICE_HEADSET_SIZE bytes when the
   microphone has a frame to send. Returns 0 otherwise.
   talking is the port's push-to-talk button. A file microphone speaks
   only while it is down. The host microphone ignores it.
   mask gives the player's pitch and whisper settings (voice_codec.h).
   NULL or two negative values leave the voice unchanged.
   Call this even when nobody speaks to keep an earpiece file running. */
int port_voice_sound_capture(int talking, const float *mask, unsigned char *frame);

/* a frame for the earpiece from a talker (an ear of voice_headset.c's:
   the game's talkers 0 to 15, then the ports' voice mail); frame NULL: the
   talker's next frame was lost */
void port_voice_sound_play(unsigned int ear, const unsigned char *frame);

/* Returns the milliseconds of sound left in a talker's queue during playback.
   Returns 0 just after the queue runs dry in a word. Otherwise returns -1
   while idle, including the initial wait for enough sound to start playing. */
int port_voice_sound_left(unsigned int ear);

/* ---- the host's own sound, for voice_sound.c ----
   A device of 16-bit samples, one channel, 8,000 a second: the sound server of a
   POSIX desktop (voice_sound_posix.c) or the wave devices of Windows
   (voice_sound_windows.c). One that is not there, goes away or says nothing for two
   seconds is let go, and asked for again every two seconds while the headset is on.
   On a POSIX desktop the first sound of a stream may take ten seconds. Until a device
   is there a read gives a quiet room and a write plays nothing, each at the device's
   pace. */

struct port_voice_device;

/* Allocates a device for the host's default microphone (record 1) or
   default output (0). The first read or write tries to open the stream.
   Returns NULL if the library is unavailable or allocation fails.
   On POSIX, the caller must keep what valid until close. The sound
   server lists the stream under that name. Windows ignores it.
   A test may name another library in PORT_ONLINE_HEADSET_LIBRARY. */
struct port_voice_device *port_voice_device_open(int record, const char *what);
/* the next count samples of the microphone (a block: 160); waits for
   them. 0 even when the device goes away, -1 on Windows for a wrong direction or count */
int port_voice_device_read(struct port_voice_device *device, short *samples, int count);
/* count samples to play (a block); waits while the device still has
   about 60 ms to play. 0 even when the device goes away, -1 on Windows for a wrong direction or count */
int port_voice_device_write(struct port_voice_device *device, const short *samples, int count);
void port_voice_device_close(struct port_voice_device *device);

/* ---- and what voice_sound.c gives the devices ---- */

/* Fills the buffer with quiet room sound when the microphone has no samples.
   These samples never start a word. They gradually bring the headset's
   estimate of the room's noise back toward its initial level. */
void port_voice_quiet_room(short *samples, int count);

/* tells the player what became of a device. told: how often this call was
   made for it, since one that comes and goes all the time is not told of
   for ever */
enum port_voice_device_news { port_voice_device_missing, port_voice_device_lost, port_voice_device_back };
void port_voice_device_tell(int record, enum port_voice_device_news news, int *told);

#endif

#endif
