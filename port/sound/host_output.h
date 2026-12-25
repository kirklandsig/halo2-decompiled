/* The host sound outputs: each one's opening call, and the bounded queue
   and writer thread they share between the mixer and the host's library. */
#ifndef PORT_SOUND_HOST_OUTPUT_H
#define PORT_SOUND_HOST_OUTPUT_H

#include "output.h"

/* What an output gives the queue. play is called on the queue's own thread
   with at most sound_host_period frames (each of sound_output_channels()
   samples, in output.h's order) and may wait for the host; it
   returns 1 when the host took every frame, 0 on a failure that ends the
   output. finish is called once for each open: with played set it first
   lets the host play what it holds, then it releases the host. reserve is the
   most frames the host keeps ahead of what it plays: a queue that had
   nothing to give for longer than that has let the host run dry. A nonzero
   held (the same number) has the queue count that as an underrun itself;
   with held zero the output counts its own (sound_host_underrun). holding,
   when the output has it, tells on the queue's thread how many frames the
   host has taken and not played yet (sound_host_unknown when it cannot
   say); the queue then follows the device's own clock with it (in
   host_output.c). All are called on the queue's thread. */
struct sound_host {
    const char *name;
    int (*play)(const int16_t *samples, unsigned frames);
    void (*finish)(int played);
    unsigned held;
    unsigned reserve;
    unsigned (*holding)(void);
};
#define sound_host_unknown (~0u)

/* Ten milliseconds: the most one host write takes. A hundred: the buffer
   the server's and the kernel library's outputs ask their hosts for (the
   server's target fill, the library's latency), as the wave output's ten
   blocks of ten. That is the default queue's whole lead: what waits in the
   queue does not help while the thread that hands it on is held up, and a
   sound is heard as soon as with less in the host's part of the lead. On a
   PC whose processors all draw, that thread was held up for 50 to 145 ms
   now and then. */
enum { sound_host_period = sound_output_rate / 100, sound_host_reserve = sound_output_rate / 10 };

/* Makes a call into a host's library on the queue's thread, with NAME, and
   waits for it, five seconds at most: 1 when it came back. A library can
   wait for ever for a server that does not answer; the game then goes on
   (0) with LATER, a queue for frames of so many CHANNELS: silence until the
   call comes back and has started an output, which then plays from it (once
   it has been opened again, with those channels), or has started none,
   which ends the queue at the mixer's next write. LATER is NULL when no
   call was made: the thread is still in one a device before was closed
   under, and until that comes back no output starts. */
int sound_host_call(void (*function)(const char *name), const char *name, unsigned channels,
                    const struct sound_sink **later);

/* Starts the queue for an output whose host is open; NULL when it cannot
   (finish has then been called). AGAIN opens the host once more after it
   failed, with the same channels, on the queue's thread, and returns 1 when
   it is open. With AGAIN NULL a failure ends the output. */
const struct sound_sink *sound_host_start(const struct sound_host *host, int (*again)(void));

/* From again, on the queue's thread: the host that opened is HOST, not the
   one the queue was started for, and AGAIN opens it from now on (auto,
   which waits for whichever of its outputs has a host first). Both have
   the same reserve. */
void sound_host_change(const struct sound_host *host, int (*again)(void));

/* How many frames of what the mixer has written the host has not played yet,
   as a mean over the last half second or so: what is heard now was mixed that
   long ago. From the start until the host's first writes it is the lead the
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
   default device, without a message: 1 when it is open; 0 when the host
   has none now but may have one later (no device, no server that answers,
   a device another program has to itself); -1 when it never will (no
   library, or one without the calls). With nothing open its play fails and
   its finish does nothing, so a queue started all the same looks for the
   host as it does for one that was lost. */
extern const struct sound_host sound_pulse_host, sound_alsa_host, sound_windows_host;
int sound_pulse_open(void);
int sound_alsa_open(void);
int sound_windows_open(void);

/* Each output's question to its host about its speakers, asked before the
   output opens when HALO2_PORT_SOUND_CHANNELS asks the host (unset or
   auto): 6 when the host's default device has the six speakers (the front
   pair, the centre, the low frequency and a rear or side pair), 2 when it
   has fewer, 0 when the library or the host gives no answer (the pair is
   then played). Each loads its library at run time like its output, waits
   at most about a second, plays nothing and says nothing. The question is
   asked just before its output's open (output.c), which takes the library
   the question loaded on Linux, so it is loaded once a device. */
unsigned sound_pulse_speakers(void);
unsigned sound_alsa_speakers(void);
unsigned sound_windows_speakers(void);

#endif
