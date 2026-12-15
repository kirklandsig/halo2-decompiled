/* The host sound outputs: each one's opening call, and the bounded queue
   and writer thread they share between the mixer and the host's library. */
#ifndef PORT_SOUND_HOST_OUTPUT_H
#define PORT_SOUND_HOST_OUTPUT_H

#include "output.h"

/* What an output gives the queue. play is called on the queue's own thread
   with at most sound_host_period frames and may wait for the host; it
   returns 1 when the host took every frame, 0 on a failure that ends the
   output. finish is called once at the end: with played set it first lets
   the host play what it holds, then it releases the host. A nonzero held
   is the most frames the host keeps ahead of what it plays; the queue then
   counts an underrun itself when it had nothing to give for longer than
   that. With held zero the output counts its own (sound_host_underrun). */
struct sound_host {
    const char *name;
    int (*play)(const int16_t *stereo, unsigned frames);
    void (*finish)(int played);
    unsigned held;
};

/* Ten milliseconds: the most one host write takes. */
enum { sound_host_period = sound_output_rate / 100 };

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

#endif
