/* Exercise the film clock and the two ends of a full sound queue on 64-bit Linux.
   Use the app tests' decoder and a device which advances only when polled.
   clang --target=x86_64-linux-gnu -std=c99 -O2 -fms-extensions -Wno-ignored-attributes -ffunction-sections \
       -Wl,--gc-sections -Wl,--wrap=nanosleep -Wl,--wrap=clock_gettime port/library/movie_queue_test.c -pthread -lm \
       -o build/movie_queue_test && build/movie_queue_test */
#include "movie.c"
#include "film_test_decoder.c"
#include <assert.h>

/* An empty film needs no disk and there is no running stream to pause. */
int port_disc_open(const char *path, struct port_disc_file *file) { abort(); }
long port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size) { abort(); }
void port_disc_close(struct port_disc_file *file) { abort(); }
void WINAPI IDirectSoundStream_Pause(LPDIRECTSOUNDSTREAM stream, DWORD pause) { abort(); }

static struct film player;
static int playing;

/* The device completes one slot when the feeder asks for space. */
static HRESULT FILM_METHOD status(LPDIRECTSOUNDSTREAM stream, DWORD *out)
{
    (void)stream;
    *out = DSSTREAMSTATUS_READY;
    if (playing)
        player.status[player.first] = 0;
    return S_OK;
}

/* Leave the packet pending for the decoder test to flush. */
static HRESULT FILM_METHOD submit(LPDIRECTSOUNDSTREAM stream, XMEDIAPACKET *in, XMEDIAPACKET *out)
{
    (void)stream;
    assert(!out && in->dwMaxSize == 512 * 4);
    return S_OK;
}

/* Count parameter records freed during decoder setup. */
static int parameters_freed;
static void release_parameters(struct library_parameters **parameters)
{
    avcodec_parameters_free(parameters);
    parameters_freed++;
}

/* A decoder batch starts one frame into a slot and ends in the next.
   Each channel must keep its own position across the boundary. */
static void decode_sound(void)
{
    struct film_decoder *sound = &player.sounds;
    uint32_t bytes = 512 * 4;
    int16_t first[2] = {0};
    assert(film_sound_open(sound, 0, 44100, 2, 0) && parameters_freed == 1);
    assert(film_queue_samples(&player, first, 1));
    assert(film_sound_decode(sound, (uint8_t *)&bytes, sizeof(bytes), 2, 512, film_queue_samples, &player));
    assert(player.pending == 1 && player.filled == 1);
    assert(player.slots[2] == 8000 && player.slots[3] == 4000);
    assert(player.filling[0] == 8000 && player.filling[1] == -4000);
    ((struct context *)sound->context)->waiting = 1;
    film_sound_stop(&player);
    assert(!((struct context *)sound->context)->waiting);
    film_decoder_close(sound);
    assert(!sound->context && !sound->packet && !sound->frame);
}

static void FILM_METHOD flush(LPDIRECTSOUNDSTREAM stream)
{
    (void)stream;
    player.status[player.first] = (DWORD)E_FAIL;
}

/* Even after a long pause the picture clock can lead the sound by
   only one slot and ten milliseconds. */
static void picture_clock(void)
{
    player.pending = film_slots;
    for (unsigned i = 0; i < film_slots; ++i) {
        player.status[i] = XMEDIAPACKET_STATUS_PENDING;
        player.slot_frames[i] = 512;
    }
    player.file.track_rate = 44100;
    double time = film_follow_sound(&player, 0.5, 0.5);
    assert(fabs(time - (512.0 / 44100 + 0.010)) < 1e-9);
    /* On the first completion after the pause the picture loses its lead. */
    player.status[player.first] = 0;
    time = film_follow_sound(&player, 0.001, time + 0.001);
    assert(fabs(time - 512.0 / 44100) < 1e-9);
}

static const char *order;
static unsigned sleeps, now_us, delay_ms;

unsigned sound_output_behind(void) { return delay_ms * (sound_output_rate / 1000); }

/* As in movie_clock_test.c, a busy poll advances the clock by ten microseconds. */
int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
    assert(clock == CLOCK_MONOTONIC);
    now_us += 10;
    *now = (struct timespec){now_us / 1000000, (now_us % 1000000) * 1000};
    return 0;
}

int __wrap_nanosleep(const struct timespec *time, struct timespec *left)
{
    if (time->tv_nsec == film_picture_poll_ns) {
        assert(!pthread_mutex_trylock(&film_open[0]->lock));
        pthread_mutex_unlock(&film_open[0]->lock);
        ++sleeps;
        now_us += time->tv_nsec / 1000;
        return 0;
    }
    /* A second sleep without progress means the feeder forgot to poll. */
    if (++sleeps > 1) {
        fprintf(stderr, "Feeder stuck after %s\n", order);
        abort();
    }
    return 0;
}

/* The second picture at 30 Hz is due at 33.33 ms. Stop just short of it
   at the end of slot 11, at the limit after slot 9, or when the output
   delay grows by 5 ms. Keep polling as the game does until it is due. */
static void frame_waits(void)
{
    static const struct {
        const char *name;
        unsigned slots_played, pending, delay_ms, extra_ms, held_ms;
    } cases[] = {
        {"late feeder", 11, 0, 95, 0, 1000},
        {"stalled device", 9, 1, 94, 0, 1000},
        {"longer output delay", 11, 1, 100, 5, 5},
        {"steady output", 11, 1, 100, 0, 0},
        {"silent film", 0, 0, 0, 0, 0}
    };
    int failures = 0;
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        struct film film = {.record.number = 2, .period = 1.0 / 30, .running = 1, .file.track_rate = 44100,
                            .stream = cases[i].slots_played ? player.stream : NULL,
                            .played = cases[i].slots_played * film_slot_frames, .pending = cases[i].pending,
                            .status = {XMEDIAPACKET_STATUS_PENDING}};
        snprintf(film.name, sizeof film.name, "%s", cases[i].name);
        assert(!pthread_mutex_init(&film.lock, NULL));
        assert(film_replace_handle(NULL, &film));
        unsigned start_us = film.stream ? 132000 : 32000;
        now_us = start_us;
        delay_ms = cases[i].delay_ms;
        sleeps = 0;
        assert(bink_is_frame_pending(&film));
        assert(film.heard > film.period - 0.002 && film.heard < film.period);
        double due_us = start_us + cases[i].held_ms * 1000 + (film.period - film.heard) * 1e6;
        delay_ms += cases[i].extra_ms;
        unsigned polls = 1;
        while (bink_is_frame_pending(&film)) {
            ++polls;
            assert(now_us < 2000000);
        }
        /* Only the last two milliseconds of a moving clock need busy polls. */
        int ok = now_us >= due_us && now_us <= due_us + 2000 && polls <= sleeps + 200 &&
                 (cases[i].held_ms ? sleeps > 0 : sleeps == 0);
        fprintf(stderr, "%s %s (%u polls, %u sleeps, picture at %u us)\n",
                ok ? "PASS" : "FAIL", film.name, polls, sleeps, now_us);
        failures += !ok;
        assert(film_replace_handle(&film, NULL));
        assert(!pthread_mutex_destroy(&film.lock));
    }
    assert(!failures);
}

/* A device can finish a slot before either thread checks it. Start
   one slot short of full. D finishes a packet, R retires completed
   packets and S submits one. On a full queue S has to poll the device,
   which then completes exactly one packet.
   Try up to six steps. A submit can also finish a packet.
   All packets are the same size, and the oldest slot is retired first. */
static void queue_orders(void)
{
    enum { depth = 6, side = depth + 1 };
    char paths[1 + 3 * side * side * side][side] = {{0}};
    int seen[side][side][side] = {{{0}}};
    int16_t packet[512 * 2] = {0};
    unsigned count = 1;
    playing = 1;
    for (unsigned i = 0; i < count; i++) {
        order = paths[i];
        unsigned sent = 0, done = 0, retired = 0;
        player.first = player.played = player.filled = 0;
        player.filling = NULL;
        player.pending = film_slots - 1;
        for (unsigned j = 0; j < film_slots; ++j) {
            player.status[j] = XMEDIAPACKET_STATUS_PENDING;
            player.slot_frames[j] = 512;
        }
        for (const char *step = order; *step; ++step) {
            if (*step == 'D')
                player.status[done++] = 0;
            else if (*step == 'R') {
                film_retire_slots(&player);
                retired = done;
            } else {
                sleeps = 0;
                if (sent == done + 1)
                    done++; /* The device has every slot. */
                retired = done;
                sent++;
                assert(film_queue_samples(&player, packet, 512));
            }
        }
        if (player.pending != film_slots - 1 + sent - retired ||
            player.first != retired || player.played != retired * 512) {
            fprintf(stderr, "Wrong queue after %s\n", order);
            abort();
        }
        if (strlen(order) == depth || seen[sent][done][retired])
            continue;
        seen[sent][done][retired] = 1;
        for (const char *step = "DRS"; *step; ++step)
            snprintf(paths[count++], side, "%s%c", order, *step);
    }
    printf("Film queue through %d steps, %u sequences\n", depth, count);
}

int main(void)
{
    static int16_t samples[film_slots * film_slot_frames * 2];
    static const struct film_stream_calls device = {.status = status, .submit = submit, .flush = flush};
    const struct film_stream_calls *calls = &device;
#define INSTALL(field, name) film_library.field = name;
    FILM_LIBRARY_CALLS(INSTALL)
#undef INSTALL
    film_library.free_parameters = release_parameters;
    assert(!pthread_mutex_init(&player.lock, NULL));
    player.channels = 2;
    player.stream = (LPDIRECTSOUNDSTREAM)&calls;
    player.slots = samples;
    /* With no complete frames the feeder is done without reading. */
    film_feeder(&player);
    assert(player.feeder_done);
    player.feeder_done = 0;
    decode_sound();
    picture_clock();
    frame_waits();
    queue_orders();
    pthread_mutex_destroy(&player.lock);
    puts("film sound queue and clock passed");
    return 0;
}
