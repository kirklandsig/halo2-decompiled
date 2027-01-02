/* Losing a headset must not stop play. The game is heard again within a retry
   of the headset's return. A second later the sound is no more than a quarter
   of the usual lead late. A smaller delay can persist.
   No piece plays twice. The first loss and return each get one line.
   Quitting leaves no device open once its last call returns.

   Each step interrupts a write or an attempt to open. A stall stops the
   card while the mixer keeps going. A nap stops both clocks of play.
   Run the queue thread once per path. Move time only at its
   waits and calls into the host. See also outputs_search_test.c.

   clang -O2 port/sound/host_output_test.c port/sound/clock_follow.c -lm -pthread -o build/host_output_test && build/host_output_test */
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <time.h>
#include "../window/window_test_search.h"
#include "../compat/not_x86/app_calls.h"

static long ms;
static int test_clock(clockid_t clock, struct timespec *t)
{
    (void)clock;
    *t = (struct timespec){ms / 1000, ms % 1000 * 1000000};
    return 0;
}

/* The simulated quit can spend its entire allowance in a device call.
   Check the time here and leave the shutdown totals to test.py. */
static int totals(FILE *file, const char *format, ...)
{
    (void)file;
    (void)format;
    return 0;
}

static int advance(const struct timespec *, struct timespec *);
static int mix_more(pthread_cond_t *, pthread_mutex_t *);
static pthread_cond_t *signaled;
#define pthread_cond_signal(condition) (signaled = (condition))
#define fprintf totals
#define clock_gettime test_clock
#define nanosleep advance
#define pthread_cond_wait mix_more
#define PORT_APP 1
#include "host_output.c"
#undef pthread_cond_wait
#undef pthread_cond_signal
#undef fprintf
#undef clock_gettime
#undef nanosleep

enum action { take, unplug, plug, fail, stall, brief, slow, dry, nap, end, stuck_at_quit };
static const char *const names[] = {
    "play", "unplug", "plug", "fail", "stall-150ms", "stall-20ms", "wait-2s", "dry", "sleep", "quit", "quit-in-call"
};
static struct path actions;
static int at, available, connected, opened, writing, lost, found, quitting, late_start;
static unsigned state, mixed, last, held;
static long returned, next_mix, retry_due;
static const char *fault;
static int pause_next, paused, stop_paused;

int port_host_fault_stack(void) { return 0; }
unsigned sound_output_channels(void) { return 2; }
void port_app_output_begin(void) { writing++; }
void port_app_output_end(void) { writing--; }
int port_app_closing(void) { return closing; }

void port_app_wait(void)
{
    if (!paused)
        return;
    if (pthread_mutex_trylock(&lock))
        fault = "pause blocks the mixer";
    else
        pthread_mutex_unlock(&lock);
    if (writing)
        fault = "pause waits for its own write";
    paused = 0;
    if (stop_paused)
        closing = quitting = 1;
}

void port_app_keep(enum port_app_kept about, const char *line)
{
    (void)about;
    lost += strstr(line, "no sound device") != NULL;
    found += strstr(line, "playing on it") != NULL;
    if (lost > 1 + late_start || found > lost)
        fault = "repeated or premature notice";
}

/* Ten milliseconds of numbered stereo frames. The queue must be free
   even in the middle of a write, close or open. */
static void mix(void)
{
    int16_t data[2 * sound_host_period];
    if (pthread_mutex_trylock(&lock)) {
        fault = "host call blocks the mixer";
        closing = 1;
        return;
    }
    pthread_mutex_unlock(&lock);
    for (unsigned i = 0; i < sound_host_period; i++) {
        mixed++;
        data[2 * i] = mixed & 0x7fff;
        data[2 * i + 1] = mixed >> 15;
    }
    if (!queue_write(data, sound_host_period))
        fault = "mixer stopped";
}

static void elapse(long duration, int playing)
{
    long until = ms + duration;
    while (ring && !closing && next_mix <= until) {
        ms = next_mix;
        next_mix += 10;
        if (playing && held)
            held -= sound_host_period;
        mix();
    }
    ms = until;
}

static int advance(const struct timespec *t, struct timespec *left)
{
    (void)left;
    /* Pause during the first sleep. Only resume can advance the game clock. */
    if (pause_next) {
        pause_next = 0;
        paused = 1;
        if (opened != !actions.length)
            fault = "pause at the wrong wait";
        return 0;
    }
    if (paused) {
        fault = "writer keeps waking while paused";
        paused = 0;
        return 0;
    }
    elapse(t->tv_sec * 1000 + (t->tv_nsec + 999999) / 1000000, 1);
    return 0;
}

static int mix_more(pthread_cond_t *condition, pthread_mutex_t *mutex)
{
    signaled = NULL;
    pthread_mutex_unlock(mutex);
    if (!starved) /* feed has finished its job and is waiting for another */
        pthread_exit(NULL);
    elapse(10, 1);
    if (count >= sound_host_period && signaled != condition)
        fault = "period ready but output still asleep";
    pthread_mutex_lock(mutex);
    return 0;
}

/* Save the queue and device depths, connection flags, loss history
   and pending overflow as the search key before trying recovery. */
static int interrupt(void)
{
    if (at == actions.length) {
        unsigned levels = 1 + capacity / sound_host_period;
        unsigned reserves = 1 + sound_host_reserve / sound_host_period;
        unsigned flags = available + 2 * connected + 4 * opened + 8 * !!stops +
                         16 * frames_gave_way + 32 * !!host + 64 * (found != lost);
        state = count / sound_host_period + levels * (held / sound_host_period + reserves * flags);
        available = 1;
        returned = ms;
    }
    int action = at < actions.length ? actions.steps[at] : take;
    at++;
    if (action == unplug)
        available = connected = 0;
    if (action == plug)
        available = 1;
    if (action == stall || action == brief)
        elapse(action == brief ? 20 : 150, 0);
    if (action == slow)
        elapse(2000, 1);
    if (action == dry) {
        held = 0;
        ms += 300;
        next_mix = ms + 10;
    }
    if (action == nap) {
        ms += 3600000;
        next_mix += 3600000;
    }
    if (action == end || action == stuck_at_quit) {
        state = max_states - 1;
        quitting = 1;
        if (!host) {
            long began = ms;
            queue_close();
            if (ms != began || ring)
                fault = "waited for an unanswered open";
        } else if (action == end)
            closing = 1;
        else {
            long began = ms;
            unsigned allowance = 3000 + (count + sound_host_reserve) / 48;
            queue_close();
            if (!thread_abandoned || ms - began > allowance)
                fault = "quit waited for the driver";
        }
    }
    if (returned && ms - returned > 1100) {
        fault = "no recovery within a retry and lead";
        closing = 1;
    }
    return action != fail;
}

static int try_open(void)
{
    if (opened || closing || writing)
        fault = "reopening an active or closing output";
    if (ms != retry_due)
        fault = "retry outside the one-second interval";
    opened = connected = interrupt() && available;
    retry_due = ms + 1000;
    return opened;
}

static int play(const int16_t *data, unsigned frames)
{
    if (!opened || writing != 1 || frames != sound_host_period)
        fault = "write without a device or wrong length";
    if (closing) {
        for (unsigned i = 0; i < 2 * frames; ++i)
            if (data[i])
                fault = "audible write while closing";
        return 1;
    }
    if (!interrupt() || !connected)
        return 0;
    if (held == sound_host_reserve)
        elapse(10, 1);
    for (unsigned i = 0; i < frames; ++i) {
        unsigned n = data[2 * i] + 32768u * data[2 * i + 1];
        if (n <= last || n > mixed)
            fault = "repeated or unknown frame";
        last = n;
    }
    held += frames;
    if (returned && ms - returned >= 1000 && mixed - last + held > lead + lead / 4 + sound_host_period)
        fault = "too far behind one second later";
    if (returned && ms - returned >= 1100)
        closing = 1;
    return 1;
}

static unsigned holding(void) { return held; }
static void finish(int played)
{
    if (!opened || writing || (played && !closing))
        fault = "close overlaps a write or closes twice";
    retry_due = ms + 1000;
    held = opened = connected = 0;
}

static const struct sound_host output = {"headset", play, finish, 0, sound_host_reserve, holding};

/* The game already has a queue when the initial open finally answers.
   If it quit in the meantime the worker must release this device. */
static void answer(const char *name)
{
    (void)name;
    interrupt();
    sound_host_start(&output, try_open);
}

static const char *replay(struct path p, unsigned *key)
{
    actions = p;
    fault = NULL;
    ms = 1000;
    at = lost = found = quitting = 0;
    mixed = last = held = 0;
    returned = 0;
    available = connected = opened = 1;
    thread_started = 1; /* Schedule the worker ourselves, after the first mix. */
    outputs = 0;
    if (late_start) {
        const struct sound_sink *later;
        if (sound_host_call(answer, "headset", 2, &later) || !later || ms != 6000)
            return "game waited for the device";
        lost = 1; /* output.c reports this timeout to the player */
    } else if (!sound_host_start(&output, try_open))
        abort();
    next_mix = ms + 10;
    while (count < lead - (pause_next && !p.length ? sound_host_period : 0))
        mix();
    if (pthread_create(&thread, NULL, feed, NULL) || pthread_join(thread, NULL))
        abort();
    clear_output();
    *key = state;
    if (opened || writing || thread_abandoned)
        return "device or writer left behind";
    if (!quitting && (!finished || !last || found != lost || (stops && !lost)))
        return "missing recovery or notice";
    return fault;
}

int main(void)
{
    unsetenv("HALO2_PORT_SOUND_QUEUE_MS");
    static const struct { const char *where; struct path path; int stop; } pauses[] = {
        {"resume during lead", {{0}, 0}, 0}, {"stop during lead", {{0}, 0}, 1},
        {"resume after unplug", {{unplug}, 1}, 0}, {"stop after unplug", {{unplug}, 1}, 1}
    };
    int failures = 0;
    for (unsigned i = 0; i < sizeof pauses / sizeof *pauses; i++) {
        unsigned key;
        pause_next = 1;
        stop_paused = pauses[i].stop;
        const char *why = replay(pauses[i].path, &key);
        if (!why && (pause_next || paused))
            why = "writer did not wait";
        printf("%s %s%s%s\n", why ? "FAIL" : "PASS", pauses[i].where, why ? ": " : "", why ? why : "");
        failures |= !!why;
    }
    int choices = sizeof names / sizeof *names;
    printf("playing ");
    failures |= search(names, choices, 6, replay);
    late_start = 1;
    printf("late open ");
    failures |= search(names, choices, 6, replay);
    return failures;
}
