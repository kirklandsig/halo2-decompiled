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

/* Talkers 0 to 15 are the game's. Talkers 16 to 19 are voice mail on the
   speakers, one for each controller port (16 plus the port). port/online
   uses the same numbers. Samples are the engine's: 8,000 a second, one
   channel. */
enum { sound_voice_talkers = 20, sound_voice_mail = 16, sound_voice_rate = 8000 };

/* The game's mix bin list (DSMIXBINS in the platform layer's sound
   header): a count and a pointer to that many pairs of a bin and a volume
   in hundredths of a decibel. */
struct port_dsmixbins;
struct sound_mix;

/* Sets the talker's speaker bins. The engine's ports 0 to 3 are the
   headsets and port 4 is the speakers. This is its mapping for port 4.
   Copies up to 8 pairs, as for a game voice. NULL restores the initial
   setting of bins 0 and 1, front left and right, at full volume.
   When replacing one nonempty list with another, the mixer keeps
   existing bins in their slots so their levels can glide during playback.
   If the new list repeats a bin or the combined list exceeds 8 pairs,
   it uses the supplied list directly. */
void SOUND_VOICE_CALL sound_voice_route(unsigned talker, const struct port_dsmixbins *bins);

/* Turns the talker on or off. With ON set the talker plays. With 0 it drops
   what it holds and ignores what comes. ON stands for the game's playback
   priority on port 4: 1 for priority 0, and 0 for priority -1. The game's
   talkers start off; the voice mail talkers start on, since the game turns
   voice mail to the speakers by a flag of its own and never by priority. */
void SOUND_VOICE_CALL sound_voice_enable(unsigned talker, int on);

/* Adds decoded samples to the talker's queue. It holds at most one second
   and drops the oldest samples first. Playback starts when the queue holds
   its lead (initially 120 ms) or the first sample has waited that long.
   A mid-word break fades over 10 ms and adds to the next talk's lead.
   If speech arrives less than 500 ms from the start of the block
   that ran dry mid-word, it resumes with a 60 ms lead.
   About every six seconds of uninterrupted playback, a live talker
   checks for excess sound to trim from later pauses. With more than
   600 ms queued it can skip a block even during speech (voice_source.c).
   Voice mail skips both cuts. New samples follow sound already mixed. */
void SOUND_VOICE_CALL sound_voice_feed(unsigned talker, const int16_t *samples, unsigned count);

/* The samples the talker holds and has not played. */
unsigned SOUND_VOICE_CALL sound_voice_held(unsigned talker);

/* Estimates the milliseconds of sound left to play, including the wait
   before playback starts. For half a second from the start of the
   block that ran dry mid-word, it returns 0 until playback resumes.
   After that, it estimates the wait using the normal lead even if
   samples that arrived during that half second get the shorter lead.
   Otherwise an empty queue gives -1. A disabled or invalid talker
   also gives -1. An engine that holds later pieces for a missing one
   gives up on the missing piece when this value gets low. */
int SOUND_VOICE_CALL sound_voice_left(unsigned talker);

/* Adds every playing talker to a block of FRAMES frames. The mixer calls
   it under the device's lock, once for every block it renders, after the
   game's voices and streams and before the input buffers' mix. MIX is
   NULL without output or for zero frames. In silence the mixer can
   advance a second at once. With a MIX, FRAMES is at most
   sound_block_frames (state.h). A longer block is ignored. */
void SOUND_VOICE_CALL sound_voice_mix(struct sound_mix *mix, unsigned frames);

#ifdef __cplusplus
}
#endif

#endif
