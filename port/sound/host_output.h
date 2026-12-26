/* The host sound outputs: each one's opening call, and the bounded queue
   and writer thread they share between the mixer and the host's library. */
#ifndef PORT_SOUND_HOST_OUTPUT_H
#define PORT_SOUND_HOST_OUTPUT_H

#include "output.h"

/* What an output gives the queue, which calls all of it on its own thread. */
struct sound_host {
    const char *name;
    /* Hands at most sound_host_period frames to the host, each of
       sound_output_channels() samples in output.h's order, and may wait for it.
       1 when the host took every frame, 0 when it failed: the queue then closes
       the output, and opens it again where it can be. */
    int (*play)(const int16_t *samples, unsigned frames);
    /* Releases the host, once for each open. With PLAYED set it first lets the
       host play what it holds. */
    void (*finish)(int played);
    /* Zero for an output that counts its own underruns (sound_host_underrun).
       Otherwise the same as RESERVE, and the queue counts them. */
    unsigned held;
    /* The most frames the host keeps ahead of what it plays: a queue with
       nothing to give for longer than that has let the host run dry. */
    unsigned reserve;
    /* How many frames the host has taken and not played yet, or
       sound_host_unknown. The queue follows the card's own clock with it
       (clock_follow.h). NULL for an output that never knows. */
    unsigned (*holding)(void);
};
#define sound_host_unknown (~0u)

/* PERIOD, 10 ms, is the most one write to a host takes. RESERVE, 100 ms, is the
   buffer that each output asks its host for. That is as much as the default
   queue keeps ahead in all, so that almost all of it lies with the host: what
   still waits in the queue does not help while the thread that hands it on is
   held up, which on a PC whose processors all draw is 50 to 145 ms now and
   then. */
enum { sound_host_period = sound_output_rate / 100, sound_host_reserve = sound_output_rate / 10 };

/* Calls FUNCTION with NAME on the queue's thread, for whatever goes into a
   host's library, and waits five seconds at most: 1 when it came back.
   A library can wait for ever for a server that does not answer. The game then
   goes on (0), with a queue in LATER for frames of so many CHANNELS, and hears
   nothing. When the call does come back and has started an output, that is
   opened once more, with those channels, and plays from this queue; when it has
   started none, the mixer's next write ends the queue.
   LATER is NULL when the call could not be made: the thread is still in the
   call of an earlier device, and no output starts until it is back. */
int sound_host_call(void (*function)(const char *name), const char *name, unsigned channels,
                    const struct sound_sink **later);

/* Starts the queue for an output whose host is open or may open later;
   NULL when it cannot (finish has then been called). AGAIN tries to open
   the host after a failure, with the same channels, on the queue's thread,
   and returns 1 when it is open. With AGAIN NULL a failure ends the output. */
const struct sound_sink *sound_host_start(const struct sound_host *host, int (*again)(void));

/* From again, on the queue's thread: the host that opened is HOST, which
   may be the one the queue was started for, and AGAIN opens it from now on
   (auto, which waits for whichever of its outputs has a host first). Both
   have the same reserve. */
void sound_host_change(const struct sound_host *host, int (*again)(void));

/* How far behind the mixer the host plays, in frames, as a mean over the
   last half second or so: what is heard now was mixed that long ago.
   From the start until the host's first writes it is the lead the
   queue keeps, and while a lost host is looked for it stays as it was. 0
   without a queue. */
unsigned sound_host_behind(void);

/* Called from play when the host reports that its device ran dry. */
void sound_host_underrun(void);

/* Six speakers on a device that takes only two: the front pair, with each of
   the others as loud on its side as in the stereo mix (routing.c). And the
   line that says so, once a process. */
void sound_fold_down(int16_t *pair, const int16_t *six, unsigned frames);
void sound_tell_folded(const char *output);

/* The outputs (the output table in output.c names them, opens them through
   sound_host_call and starts the queue). Each has what it gives the queue
   and its open, which loads its library at run time and opens the host's
   default device or the one named for ALSA. It says when it folds six
   channels down to two. 1 when it is open; 0 when the host
   has none now but may have one later (no device, no server that answers,
   a device another program has to itself); -1 when it never will (no
   library, or one that lacks the calls or a part its device needs). With
   nothing open its play fails and its finish does nothing, so a queue
   started all the same looks for the host as it does for one that was
   lost. */
extern const struct sound_host sound_pulse_host, sound_alsa_host, sound_windows_host;
int sound_pulse_open(void);
int sound_alsa_open(void);
int sound_windows_open(void);

/* Each output's question to its host about its speakers, asked before the
   output opens when HALO2_PORT_SOUND_CHANNELS asks the host (unset or
   auto): 6 when the device offers the six speakers (the front pair, the
   center, the low frequency and a rear or side pair), 2 for other layouts,
   0 when the library or the host gives no answer (the pair is then played).
   Each loads its library at run time like its output, plays nothing and
   says nothing. The server's question allows about a second. The question
   is asked just before its output's open (output.c), which takes the
   library the question loaded on Linux, so the two share one load.
   sound_host_silent is the sound server's: it took the connection and said
   nothing for that second. Its library's open would wait on, for half a
   minute or for ever. */
#define sound_host_silent (~0u)
unsigned sound_pulse_speakers(void);
unsigned sound_alsa_speakers(void);
unsigned sound_windows_speakers(void);

#endif
