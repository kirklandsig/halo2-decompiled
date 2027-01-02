/* Pause a film while reading or queuing sound or during either of the feeder's waits.
   The app can resume or stop once the feeder sleeps on the app's condition.
   clang -std=c99 -O2 -no-pie -fms-extensions -Wno-ignored-attributes -ffunction-sections \
       -Wl,--gc-sections -Wl,--wrap=nanosleep -Wl,--wrap=pthread_cond_wait port/library/movie_pause_test.c \
       -pthread -lm -o build/movie_pause_test && build/movie_pause_test */
#define PORT_APP 1
#include "../compat/not_x86/app_calls.h"
#include "movie.c"
#include "film_test_decoder.c"
#include "../compat/not_x86/app_internal.h"
#include <assert.h>

extern void port_app_drain(void), port_window_on_close(void), port_app_exit(int);
#include "../compat/not_x86/app_clock.h"

static struct port_session app = {.lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER};
struct port_session *session = &app;
int finishing;
_Noreturn void port_leave(void) { pthread_exit(NULL); }

static struct film player;
static enum pause_point { during_read, between_packets, between_slots, full_queue, failed_read } pause_at;
static unsigned sent, sleeps, waits;
static int stop, worked_while_paused;

/* Only the feeder runs until the join. Give the app its turn at the real pause wait. */
int __wrap_pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *lock)
{
    assert(condition == &app.changed && lock == &app.lock && app.pause_start);
    assert(!pthread_mutex_trylock(&player.lock));
    if (pause_at == during_read && ((struct context *)player.sounds.context)->total_frames)
        worked_while_paused = 1;
    if (player.feeder_asks && !stop) {
        player.feeder_asks = 0;
        ++player.picture_file_generation; /* The disk is back on resume. */
    }
    pthread_mutex_unlock(&player.lock);
    ++waits;
    app.stop = finishing = stop;
    app.pause_start = 0;
    return 0;
}

int __wrap_nanosleep(const struct timespec *time, struct timespec *left)
{
    assert(time->tv_nsec == film_slot_poll_ns);
    assert(!pthread_mutex_trylock(&player.lock));
    pthread_mutex_unlock(&player.lock);
    if (++sleeps == 1)
        app.pause_start = 1;
    else
        player.stop = 1; /* bound a broken wait */
    return 0;
}

/* Each packet is a length and the decoded byte count for one or two stereo slots. */
long port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size)
{
    worked_while_paused |= !!app.pause_start;
    if (pause_at == failed_read && sent && !file->descriptor) {
        errno = EIO;
        return -1;
    }
    unsigned frames = film_slot_frames * (pause_at == between_slots ? 2 : 1);
    uint32_t word = place % 8 ? frames * 4 : 4;
    assert(size == sizeof(word));
    memcpy(bytes, &word, size);
    if (pause_at == during_read && place == 4)
        app.pause_start = 1;
    return size;
}

int port_disc_open(const char *path, struct port_disc_file *file)
{
    assert(!app.pause_start && file == &player.file.sounds);
    file->descriptor = 1;
    return 0;
}

void port_disc_close(struct port_disc_file *file) { assert(!app.pause_start && file == &player.file.sounds); }
void WINAPI IDirectSoundStream_Pause(LPDIRECTSOUNDSTREAM stream, DWORD pause) { assert(pause == DSSTREAMPAUSE_PAUSE); }
void port_app_keep(enum port_app_kept about, const char *text) { abort(); }
unsigned port_app_word(uintptr_t address, const char *place)
{
    assert(address <= UINT32_MAX);
    return (unsigned)address;
}

static HRESULT FILM_METHOD status(LPDIRECTSOUNDSTREAM stream, DWORD *out)
{
    worked_while_paused |= !!app.pause_start;
    if (!app.pause_start)
        player.status[player.first] = 0;
    *out = DSSTREAMSTATUS_READY;
    return S_OK;
}

static HRESULT FILM_METHOD submit(LPDIRECTSOUNDSTREAM stream, XMEDIAPACKET *in, XMEDIAPACKET *out)
{
    worked_while_paused |= !!app.pause_start;
    if (++sent == 1 && (pause_at == between_packets || pause_at == between_slots))
        app.pause_start = 1;
    return S_OK;
}

int main(void)
{
    static const struct {
        const char *where;
        enum pause_point at;
        unsigned packets, before, after, sleeps;
    } cases[] = {
        {"during a read", during_read, 1, 0, 1, 0},
        {"between packets", between_packets, 2, 1, 2, 0},
        {"between slots", between_slots, 1, 1, 2, 0},
        {"full queue", full_queue, film_slots + 1, film_slots, film_slots + 1, 1},
        {"failed read", failed_read, 2, 1, 2, 1}
    };
    static int16_t slots[film_slots * film_slot_frames * 2];
#ifdef __aarch64__
    /* The app reads four-byte addresses from the game's stream table. */
    static DWORD device[7];
    device[3] = PORT_STORE(status);
    device[4] = PORT_STORE(submit);
    DWORD calls = PORT_STORE(device);
#else
    static const struct film_stream_calls device = {.status = status, .submit = submit};
    const struct film_stream_calls *calls = &device;
#endif
    uint32_t index[film_slots + 2], packet;
    int failures = 0;
#define INSTALL(field, name) film_library.field = name;
    FILM_LIBRARY_CALLS(INSTALL)
#undef INSTALL
    for (unsigned i = 0; i < film_slots + 2; ++i)
        index[i] = 8 * i;
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        for (stop = 0; stop <= 1; ++stop) {
            pause_at = cases[i].at;
            app.pause_start = app.stop = finishing = worked_while_paused = 0;
            sent = sleeps = waits = 0;
            player = (struct film){.file = {.index = index, .complete_frames = cases[i].packets,
                                            .tracks = 1, .track_rate = 44100},
                                   .channels = 2, .sound_buffer = (uint8_t *)&packet, .slots = slots,
                                   .stream = (LPDIRECTSOUNDSTREAM)&calls};
            assert(!pthread_mutex_init(&player.lock, NULL));
            assert(film_sound_open(&player.sounds, 0, 44100, 2, 0));
            film_sound_start(&player);
            assert(player.feeder_started && !pthread_join(player.feeder, NULL));
            unsigned expected = stop ? cases[i].before : cases[i].after;
            int ok = waits == 1 && !worked_while_paused && sleeps == cases[i].sleeps &&
                     sent == expected && player.feeder_done == !stop;
            printf("%s %s, %s (waits=%u sleeps=%u packets=%u worked_while_paused=%d)\n", ok ? "PASS" : "FAIL",
                   cases[i].where, stop ? "stop" : "resume", waits, sleeps, sent, worked_while_paused);
            failures += !ok;
            film_decoder_close(&player.sounds);
            assert(!pthread_mutex_destroy(&player.lock));
        }
    }
    return failures != 0;
}
