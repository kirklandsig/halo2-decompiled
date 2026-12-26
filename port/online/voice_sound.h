/* port: the sound headset (voice_sound.c), the one that captures and plays
   sound: what voice_headset.c calls, and below that the host's own sound
   devices, which each kind of host has in a file of its own. online_host.h says
   which settings turn the headset on. Host code. */
#ifndef PORT_ONLINE_VOICE_SOUND_H
#define PORT_ONLINE_VOICE_SOUND_H

#ifdef PORT_ONLINE_NATIVE

/* a change to either setting reopens both, starting the earpiece's file anew:
   1 when the headsets are sound ones, 0 when they are the scripted ones */
int port_voice_sound_settings(void);

/* the microphone's next frame, if there is one to send: 1 with the
   PORT_VOICE_HEADSET_SIZE bytes filled, 0 with none. talking: the port's
   push to talk (a microphone that is a file speaks only then). mask: the
   voice mask of the player who speaks, its pitch and its whisper
   (voice_codec.h); both less than 0, or NULL: the voice as it is. Also keeps
   an earpiece that is a file going, so it is called all the time */
int port_voice_sound_capture(int talking, const float *mask, unsigned char *frame);

/* a frame for the earpiece from a talker (an ear of voice_headset.c's:
   the game's talkers 0 to 15, then the ports' voice mail); frame NULL: the
   talker's next frame was lost */
void port_voice_sound_play(unsigned int ear, const unsigned char *frame);

/* the milliseconds of sound the earpiece still has to play from an ear's
   talk, 0 just after it runs dry in a word, or -1 otherwise when idle */
int port_voice_sound_left(unsigned int ear);

/* ---- the host's own sound, for voice_sound.c ----
   A device of 16-bit samples, one channel, 8,000 a second: the sound server of a
   POSIX desktop (voice_sound_posix.c) or the wave devices of Windows
   (voice_sound_windows.c). One that is not there, or goes away, is asked for
   again every two seconds while the headset is on. Until it is there a read gives
   a quiet room and a write plays nothing, each at the device's pace. */

struct port_voice_device;

/* the host's default microphone (record 1) or its default output (0),
   under a name for the sound server's lists, kept until close. NULL when
   the library or memory is lacking. A test may name another library in
   PORT_ONLINE_HEADSET_LIBRARY */
struct port_voice_device *port_voice_device_open(int record, const char *what);
/* the next count samples of the microphone (a block: 160); waits for
   them. 0 even when the device goes away, -1 on Windows for a wrong direction or count */
int port_voice_device_read(struct port_voice_device *device, short *samples, int count);
/* count samples to play (a block); waits while the device still has
   about 60 ms to play. 0 even when the device goes away, -1 on Windows for a wrong direction or count */
int port_voice_device_write(struct port_voice_device *device, const short *samples, int count);
void port_voice_device_close(struct port_voice_device *device);

/* ---- and what voice_sound.c gives the devices ---- */

/* samples of a room in which nobody speaks, as loud as the headset takes one
   to be at first, for a microphone that has none to give. They never
   begin a word, and after them the headset takes the room for as quiet as at first */
void port_voice_quiet_room(short *samples, int count);

/* tells the player what became of a device. told: how often this call was
   made for it, since one that comes and goes all the time is not told of
   for ever */
enum port_voice_device_news { port_voice_device_missing, port_voice_device_lost, port_voice_device_back };
void port_voice_device_tell(int record, enum port_voice_device_news news, int *told);

#endif

#endif
