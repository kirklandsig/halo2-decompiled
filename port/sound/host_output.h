/* The host sound outputs: each one's opening call, and the bounded queue
   and writer thread they share between the mixer and the host's library. */
#ifndef PORT_SOUND_HOST_OUTPUT_H
#define PORT_SOUND_HOST_OUTPUT_H

#include "output.h"

/* What an output gives the queue. play is called on the queue's own thread
   with at most sound_host_period frames (each of sound_output_channels()
   samples, in output.h's order) and may wait for the host; it
   returns 1 when the host took every frame, 0 on a failure that ends the
   output, and sound_host_lost when the host's device is gone and the
   frames with it (below). finish is called once at the end: with played set it first lets
   the host play what it holds, then it releases the host. reserve is the
   most frames the host keeps ahead of what it plays: a queue that had
   nothing to give for longer than that has let the host run dry. A nonzero
   held (the same number) has the queue count that as an underrun itself;
   with held zero the output counts its own (sound_host_underrun). holding,
   when the output has it, tells on the queue's thread how many frames the
   host has taken and not played yet (sound_host_unknown when it cannot
   say); the queue then follows the device's own clock with it (in
   host_output.c). */
struct sound_host {
    const char *name;
    int (*play)(const int16_t *samples, unsigned frames);
    void (*finish)(int played);
    unsigned held;
    unsigned reserve;
    unsigned (*holding)(void);
};
#define sound_host_unknown (~0u)

/* Ten milliseconds: the most one host write takes. Fifty: the buffer the
   server's and the kernel library's outputs ask their hosts for (the
   server's target fill, the library's latency); the wave output keeps ten
   blocks of ten. */
enum { sound_host_period = sound_output_rate / 100, sound_host_reserve = sound_output_rate / 20 };

/* A device that goes away while the game runs (a card pulled out, a sound
   server that ends or starts again): the output lets it go, drops the
   frames that come and asks for a device again every second until one
   opens. play returns sound_host_lost for each write until then, and the
   queue holds its lead back again meanwhile, so the device that comes has
   as much ahead of it as the first had. lost notes the time and says so,
   due says whether a second has passed since the last asking (and counts
   it as asked), back says that a device plays again. All on the queue's
   thread. */
enum { sound_host_lost = 2 };
void sound_host_device_lost(const char *output);
int sound_host_device_due(void);
void sound_host_device_back(const char *output);

/* Starts the queue and its thread for an output whose host is open; NULL
   when the thread cannot start (finish has then been called). */
const struct sound_sink *sound_host_start(const struct sound_host *host);

/* Called from play when the host reports that its device ran dry. */
void sound_host_underrun(void);

/* The outputs (the output table in output.c names them). Each loads its
   library at run time, opens the host's default device and starts the
   queue, or returns NULL without a message. */
const struct sound_sink *sound_pulse_open(void);
const struct sound_sink *sound_alsa_open(void);
const struct sound_sink *sound_windows_open(void);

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
