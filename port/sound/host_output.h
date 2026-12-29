/* The host sound outputs: each one's opening call, and the bounded queue
   and writer thread they share between the mixer and the host's library. */
#ifndef PORT_SOUND_HOST_OUTPUT_H
#define PORT_SOUND_HOST_OUTPUT_H

#include "output.h"

/* Tells where the sound goes from now on, with printf's arguments. The message goes to standard error or, in an app, to
   port_app_keep. The app keeps the latest such line in the report regardless of how many log entries follow. */
#ifdef PORT_APP
#define sound_tell_where(...) \
    do { \
        char line[400]; \
        snprintf(line, sizeof(line), __VA_ARGS__); \
        port_app_keep(PORT_KEPT_SOUND, line); \
    } while (0)
#else
#define sound_tell_where(...) fprintf(stderr, __VA_ARGS__)
#endif

/* What an output gives the queue, which calls all of it on its own thread. */
struct sound_host {
    const char *name;
    /* Hands at most sound_host_period frames to the host, each of
       sound_output_channels() samples in output.h's order, and may wait for it.
       1 when the host took every frame, 0 when it failed: the queue then closes
       the output, and opens it again where it can be. */
    int (*play)(const int16_t *samples, unsigned frames);
    /* Releases the host, once for each open. PLAYED asks the output to let
       the host play what it holds first. Android closes without waiting. */
    void (*finish)(int played);
    /* An underrun means the host ran out of sound. Set to 1 for the queue to
       count them after it has sent at least RESERVE frames. With 0 the output
       reports them itself through sound_host_underrun. */
    int queue_counts_underruns;
    /* The target buffer size in frames. The queue uses it to estimate
       when the host runs dry. The actual playback delay can be longer. */
    unsigned reserve;
    /* How many frames the host has taken and not played yet, or
       sound_host_unknown. The queue follows the card's own clock with it
       (clock_follow.h). NULL for an output that never knows. */
    unsigned (*holding)(void);
};
#define sound_host_unknown (~0u)

/* PERIOD is the most sound one write carries, 10 ms. The write itself
   may take longer. RESERVE is the 100 ms of buffer each output asks
   its host for. This equals the default lead, so the host can hold
   almost all of it. The lead is how far the queue lets the host play
   behind the mixer. Frames still in the queue cannot help while the
   writer thread is held up. On a PC where all processors draw, that
   sometimes lasts 50 to 145 ms. */
enum { sound_host_period = sound_output_rate / 100, sound_host_reserve = sound_output_rate / 10 };

/* Runs FUNCTION with NAME on the queue's thread for calls into the host
   library. Returns 1 if the call finishes while the game waits.
   The usual timeout is five seconds. Time spent asleep may extend it.
   If the call has already started an output, wait for it to return.
   A library can wait forever for a server that does not answer.
   On timeout, return 0 and put a queue for CHANNELS in LATER if possible.
   The game continues in silence. If the call later starts an output,
   the thread reopens it with those channels and plays from this queue.
   If it starts none, the mixer's next write ends the queue.
   A return of 0 with LATER set to NULL means no queue is available.
   The thread may be unavailable, an output may already be open, or
   allocation may fail. A thread still in an abandoned call must return
   before another output can start. */
int sound_host_call(void (*function)(const char *name), const char *name, unsigned channels,
                    const struct sound_sink **later);

/* Starts the queue for an output whose host is open or may open later;
   NULL when it cannot (finish has then been called). AGAIN tries to open
   the host after a failure, with the same channels, on the queue's thread,
   and returns 1 when it is open. With AGAIN NULL a failure ends the output. */
const struct sound_sink *sound_host_start(const struct sound_host *host, int (*again)(void));

/* Sets the queue's host to HOST and its retry function to AGAIN.
   Call this from the retry function on the queue's thread when automatic
   selection finds the first available host. It may be the original host.
   The old and new hosts must have the same reserve. */
void sound_host_change(const struct sound_host *host, int (*again)(void));

/* How far behind the mixer the host plays, in frames, as a mean over the
   last half second or so: what is heard now was mixed that long ago.
   From the start until the host's first writes it is the lead the
   queue keeps, and while a lost host is looked for it stays as it was. 0
   without a queue. */
unsigned sound_host_behind(void);

/* How many full writes an output holds back before it starts its device, so that
   one late write cannot leave the device dry at once: as much sound as the queue
   keeps ahead, but at least three writes and at most the host's reserve. The
   default queue gives the whole reserve, and a shorter one is heard sooner. */
unsigned sound_host_first_writes(void);

/* Called from play when the host reports that its device ran dry. */
void sound_host_underrun(void);

/* sound_fold_down mixes FRAMES frames of six channels from SIX down to two in
   PAIR, for a device that takes only two. Each side gets about 0.707 of
   the center and its rear speaker, and half the low-frequency channel.
   Native stereo routing can use other rear gains (routing.c). sound_tell_folded prints
   the line that says so for the output named OUTPUT, once a process. Both are
   in output.c. */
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

/* Each function asks the host which speakers its default device offers.
   ALSA asks the named device if one is set. PulseAudio and Windows return
   6 for a front pair, a center speaker, a low-frequency speaker and a rear
   or side pair. ALSA returns 6 for a minimum of six channels. Otherwise
   it requires a minimum above one, a maximum of at least six and a map
   of the six speakers. The functions return 2 for other layouts.
   PulseAudio returns sound_host_silent on timeout. Other query failures
   return 0. With HALO2_PORT_SOUND_CHANNELS unset
   or set to auto, output.c uses stereo for an answer of 0.
   Each function loads its library at run time, plays nothing and prints
   nothing. On Linux the open that follows uses the same library load.
   The sound server gets about a second to answer. sound_host_silent means
   the time runs out while connecting or waiting for the speaker list.
   Opening the output could take half a minute or wait forever.
   When automatic output selection has several outputs to try, it asks
   even with a fixed channel count so it can skip a silent server. */
#define sound_host_silent (~0u)
unsigned sound_pulse_speakers(void);
unsigned sound_alsa_speakers(void);
unsigned sound_windows_speakers(void);

#endif
