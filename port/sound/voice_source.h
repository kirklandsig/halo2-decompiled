/* The speakers' voice: one extra source of the sound device, fed by the
   voice engine (port/online) with the talkers the game plays on the
   speakers, and mixed into the device's stream at each talker's own mix
   bins, so every output carries it with the game's sound. Host C; the
   engine calls the first five, the mixer the last. */
#ifndef PORT_SOUND_VOICE_SOURCE_H
#define PORT_SOUND_VOICE_SOURCE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The calls are the host's plain C calls, whatever the caller's own
   default is (the game's files are built with another). */
#define SOUND_VOICE_CALL __attribute__((cdecl))

/* Talkers are numbered as port/online numbers its ears: the game's
   talkers 0 to 15, then voice mail on the speakers 16 to 19 (16 plus the
   port). Samples are the engine's: 8,000 a second, one channel. */
enum { sound_voice_talkers = 20, sound_voice_mail = 16, sound_voice_rate = 8000 };

/* The game's mix bin list (DSMIXBINS in the platform layer's sound
   header): a count and a pointer to that many pairs of a bin and a volume
   in hundredths of a decibel. */
struct port_dsmixbins;
struct sound_mix;

/* The talker's bins on the speakers, as the game gives them for the
   engine's port 4 (copied as a game voice's are: at most 8 pairs). NULL:
   bins 0 and 1, front left and right, at full volume (the start). While
   the talker plays, its levels glide to the new list's. */
void SOUND_VOICE_CALL sound_voice_route(unsigned talker, const struct port_dsmixbins *bins);

/* Port 4's playback priority: on (priority 0) plays the talker, off
   (priority -1) drops what it holds and ignores what comes. The game's
   talkers start off; the voice mail talkers start on, since the game turns
   voice mail to the speakers by a flag of its own and never by priority. */
void SOUND_VOICE_CALL sound_voice_enable(unsigned talker, int on);

/* Adds decoded samples to the talker's queue (1 s at most: the oldest
   give way). A talker starts to play when it holds 120 ms, or when its
   first sample has waited that long. When its queue runs dry it plays
   nothing and waits again: for 60 ms when that was in the middle of a word,
   and then a little longer before the next talk. A game's talker that has
   held more than it needs for six seconds leaves as much out of its pauses
   (voice_source.c). Samples fed at a moment play after the sound the device
   has rendered up to that moment. */
void SOUND_VOICE_CALL sound_voice_feed(unsigned talker, const int16_t *samples, unsigned count);

/* The samples the talker holds and has not played. */
unsigned SOUND_VOICE_CALL sound_voice_held(unsigned talker);

/* The milliseconds until the talker has played all that it holds, its wait
   before a talk counted; 0 when it has just run dry in the middle of a
   word; -1 when nothing of a talk is there. An engine that holds later
   pieces back for a missing one gives the missing one up when this gets
   low. */
int SOUND_VOICE_CALL sound_voice_left(unsigned talker);

/* The mixer's call, under the device's lock, once for every block it
   renders, after the game's voices and streams and before the input
   buffers' mix: adds every playing talker to the block (mix NULL: the
   silent output, which only moves the talkers on). */
void SOUND_VOICE_CALL sound_voice_mix(struct sound_mix *mix, unsigned frames);

#ifdef __cplusplus
}
#endif

#endif
