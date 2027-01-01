/* Simulates Windows sound playback and the default device's speaker
   query for test.py. It answers the calls that output_windows.c makes.
   test_windows.py builds it into a DLL that exports them under the
   system's names. WINDOWS_STAND_IN_EXPORTS in test_build.py pairs each
   system name with its function here, such as waveOutOpen with
   stand_in_open. See outputs_test_host.h for the settings.

   For playback, start at stand_in_open. The play thread returns blocks
   when their sound finishes. For the speaker query, start at stand_in_setup,
   which builds the tables of calls for the three objects below. */
#include "outputs_test_host.h"
#ifdef SOUND_SEARCH
extern int reject_write, stop_playing;
void heard(const int16_t *, unsigned, unsigned, int);
#endif
#include "bytes.h"
#include "com_windows.h"

/* The block and sample description as output_windows.c gives them. */
struct stand_in_block {
    char *samples;
    uint32_t size, recorded;
    uintptr_t caller;
    uint32_t state, repeats;
    struct stand_in_block *link;
    uintptr_t system;
};
struct stand_in_shape {
    uint16_t kind, channels;
    uint32_t rate, bytes_per_second;
    uint16_t frame_bytes, bits, trailing;
};
/* The extension starts immediately after the plain format, before any structure padding. */
enum { plain_bytes = 18, extension_bytes = 22, mix_format_bytes = plain_bytes + extension_bytes,
       extended_tag = 0xfffe, pcm_tag = 1 };
/* The state bits: done, prepared, held by the device; the answers: a bad
   argument, still playing, not prepared. */
enum { block_done = 1, block_prepared = 2, block_held = 0x10 };
enum { answer_bad = 11, answer_playing = 33, answer_unprepared = 34 };

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t queued = PTHREAD_COND_INITIALIZER; /* a block written, or the pause ended */
enum { max_blocks = 64 };
static struct stand_in_block *held[max_blocks];
static uint64_t due[max_blocks];
static unsigned held_count;
static int running;
static pthread_t player;
static int player_started;
static int token;

/* The wave calls' other answers. Then the blocks that a stuck device still has
   after its close: their addresses (kept), a copy of each block's record from
   that time (kept_as), and when the device writes to them (kept_until). */
enum { answer_error = 1, answer_no_device = 2, answer_allocated = 4, answer_no_driver = 6, answer_bad_format = 32 };
static struct stand_in_block *kept[max_blocks], kept_as[max_blocks];
static unsigned kept_count;
static uint64_t kept_until;

/* Waits once on the device's lock for up to about 10 ms or until the
   monotonic deadline, whichever comes first. A write can end the wait
   early. The play loop checks the time again after each wait. */
static void wait_until(uint64_t when)
{
    uint64_t now = port_monotonic_us();
    unsigned long us = when > now + 10000 ? 10000 : when > now ? (unsigned long)(when - now) : 0;
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_nsec += (long)us * 1000 + 1000;
    if (deadline.tv_nsec >= 1000000000) {
        deadline.tv_nsec -= 1000000000;
        ++deadline.tv_sec;
    }
    pthread_cond_timedwait(&queued, &lock, &deadline);
}

/* Returns a block to the caller while preserving its preparation and other flags. */
static void mark_done(struct stand_in_block *block)
{
    block->state = (block->state & ~(uint32_t)block_held) | block_done;
}

/* The device's own thread marks each block done when its time has come,
   and lists it ("late", microseconds and the frames taken by then) when
   it was held up 20 ms or more past that time. Like a system library's it
   never ends, so a program that unloaded this library would lose the code
   from under it at its next wake. */
static void *play(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        uint64_t now = port_monotonic_us();
        if (kept_count && now >= kept_until) {
            /* The stuck device's late end. List each block whose record
               changed since the close, then write over its samples and
               mark it done. */
            for (unsigned i = 0; i < kept_count; ++i) {
                if (memcmp(kept[i], &kept_as[i], sizeof(kept_as[i])))
                    note("kept block changed");
                memset(kept[i]->samples, 0x5a, kept[i]->size);
                mark_done(kept[i]);
            }
            kept_count = 0;
        }
        while (running && !stuck && held_count && !paused && now >= due[0]) {
            if (now - due[0] >= 20000) {
                char line[64];
                snprintf(line, sizeof(line), "late %lu %lu", (unsigned long)(now - due[0]), taken);
                note(line);
            }
            mark_done(held[0]);
            memmove(held, held + 1, (held_count - 1) * sizeof(held[0]));
            memmove(due, due + 1, (held_count - 1) * sizeof(due[0]));
            --held_count;
        }
        wait_until(running && held_count && !paused ? due[0] : now + 10000);
    }
    return NULL;
}

unsigned __stdcall stand_in_open(void **device, unsigned which, const struct stand_in_shape *shape, uintptr_t notice,
                                 uintptr_t word, uint32_t flags)
{
    char line[160];
    setup();
    snprintf(line, sizeof(line), "open %u %u %u %u %u %u %u %u %u %u %u", which, shape->kind, shape->channels,
             shape->rate, shape->bytes_per_second, shape->frame_bytes, shape->bits, shape->trailing,
             (unsigned)notice, (unsigned)word, flags);
    note(line);
    frame_bytes = shape->frame_bytes ? shape->frame_bytes : 4;
    if (shape->kind == extended_tag && shape->trailing >= extension_bytes) {
        /* the extended format's 22 bytes, read where the system reads
           them: after the plain format's 18 */
        const unsigned char *more = (const unsigned char *)shape + plain_bytes;
        /* The format identifier follows the valid bits and speaker mask. Log it in byte order. */
        enum { id_offset = 2 + 4, id_bytes = extension_bytes - id_offset };
        char id[2 * id_bytes + 2]; /* hex pairs, hyphen and terminator */
        unsigned at = 0;
        for (unsigned i = 0; i < id_bytes; ++i) {
            if (i == 4)
                id[at++] = '-';
            snprintf(id + at, sizeof(id) - at, "%02x", more[id_offset + i]);
            at += 2;
        }
        snprintf(line, sizeof(line), "extended %u %lu %s",
                 (unsigned)sound_le16(more), (unsigned long)sound_le32(more + 2), id);
        note(line);
    }
    stall("open");
    if (refused("wave")) {
        finish("refused");
        return answer_error;
    }
    if (refused("six") && shape->channels > 2) {
        finish("refused");
        return answer_bad_format;
    }
    read_loss_setting();
    if (gone && !lose_halfway && still_gone()) {
        finish("refused");
        return lose_taken ? answer_allocated : answer_no_device;
    }
    if (!player_started && !pthread_create(&player, NULL, play, NULL)) {
        pthread_detach(player);
        player_started = 1;
    }
    if (!player_started)
        return answer_error;
    pthread_mutex_lock(&lock);
    held_count = 0;
    paused = 0;
    running = 1;
    pthread_mutex_unlock(&lock);
    *device = &token;
    return 0;
}

unsigned __stdcall stand_in_prepare(void *device, struct stand_in_block *block, unsigned size)
{
    (void)device;
    if (size != sizeof(*block))
        return answer_bad;
    block->state |= block_prepared;
    return 0;
}

unsigned __stdcall stand_in_unprepare(void *device, struct stand_in_block *block, unsigned size)
{
    (void)device;
    if (size != sizeof(*block))
        return answer_bad;
    pthread_mutex_lock(&lock);
    unsigned answer = block->state & block_held ? answer_playing : 0;
    if (!answer)
        block->state &= ~(uint32_t)block_prepared;
    pthread_mutex_unlock(&lock);
    return answer;
}

unsigned __stdcall stand_in_write(void *device, struct stand_in_block *block, unsigned size)
{
    (void)device;
    if (size != sizeof(*block) || held_count == max_blocks)
        return answer_bad;
    if (!(block->state & block_prepared))
        return answer_unprepared;
    held_up();
#ifdef SOUND_SEARCH
    if (reject_write)
        return answer_no_driver;
    if (!stop_playing)
        heard((int16_t *)block->samples, block->size / frame_bytes, frame_bytes / 2, 0);
#endif
    if (failing())
        return answer_error;
    if (lost_now() && !stuck)
        return answer_no_driver;
    pthread_mutex_lock(&lock);
    for (unsigned i = 0; i < kept_count; ++i)
        if (block == kept[i])
            note("kept block given again");
    block->state = (block->state & ~(uint32_t)block_done) | block_held;
    if (stuck) {
        /* taken, and never played */
        held[held_count++] = block;
        pthread_mutex_unlock(&lock);
        return 0;
    }
    ran_dry("dry");
    take(NULL, block->size / frame_bytes, 0);
    held[held_count] = block;
    due[held_count++] = play_end;
    pthread_cond_signal(&queued);
    pthread_mutex_unlock(&lock);
    /* recorded outside the lock, so the device's thread never waits for
       the file (only the output's one thread writes) */
    if (frames_file)
        fwrite(block->samples, frame_bytes, block->size / frame_bytes, frames_file);
    return 0;
}

struct stand_in_position { uint32_t kind, samples, unused; };
enum { position_in_samples = 2 };

/* Estimates how many frames the listener has heard with a headset delay.
   The playback clock runs even while the device holds the blocks on pause.
   Returns answer_bad if the delay is zero, the device or record size is
   wrong, or the caller asks for a position in units other than samples. */
unsigned __stdcall stand_in_position(void *device, struct stand_in_position *time, unsigned size)
{
    unsigned long later = headset_ms();
    if (!later || device != &token || size != sizeof(*time) || time->kind != position_in_samples)
        return answer_bad;
    pthread_mutex_lock(&lock);
    unsigned long pending = ahead() + later * (rate / 1000);
    time->samples = taken > pending ? taken - pending : 0;
    pthread_mutex_unlock(&lock);
    return 0;
}

unsigned __stdcall stand_in_reset(void *device)
{
    (void)device;
    if (stuck) {
        note("reset fails");
        return answer_no_driver;
    }
    pthread_mutex_lock(&lock);
    for (unsigned i = 0; i < held_count; ++i)
        mark_done(held[i]);
    held_count = 0;
    play_end = port_monotonic_us();
    paused = 0;
    pthread_mutex_unlock(&lock);
    note("reset");
    return 0;
}

/* Pauses playback and saves the time of the first pause for restart.
   Returns 0 on success. In the "halfway" test the device refuses to
   pause until its return time and reports answer_no_driver.
   If the device runs out of sound before the pause, log that gap first. */
unsigned __stdcall stand_in_pause(void *device)
{
    (void)device;
    if (lose_halfway && gone) {
        if (port_monotonic_us() < gone_until) {
            note("pause fails");
            return answer_no_driver;
        }
        gone = 0;
    }
    pthread_mutex_lock(&lock);
    ran_dry("dry");
    if (!paused) {
        paused = 1;
        paused_at = port_monotonic_us();
    }
    pthread_mutex_unlock(&lock);
    note("pause");
    return 0;
}

/* Ends the pause and returns 0. Each block still held is due later by the
   length of the pause. So is the end of the sound, unless it came before
   the pause. */
unsigned __stdcall stand_in_restart(void *device)
{
    (void)device;
    pthread_mutex_lock(&lock);
    if (paused) {
        uint64_t shift = port_monotonic_us() - paused_at;
        for (unsigned i = 0; i < held_count; ++i)
            due[i] += shift;
        if (play_end > paused_at)
            play_end += shift;
        paused = 0;
    }
    pthread_cond_signal(&queued);
    pthread_mutex_unlock(&lock);
    note("restart");
    return 0;
}

unsigned __stdcall stand_in_close(void *device)
{
    (void)device;
    if (stuck && held_count) {
        /* the blocks stay with the device: written to 1.1 s after the
           next one can open, whether it has opened or not */
        pthread_mutex_lock(&lock);
        memcpy(kept, held, held_count * sizeof(held[0]));
        kept_count = held_count;
        for (unsigned i = 0; i < kept_count; ++i)
            kept_as[i] = *kept[i];
        kept_until = gone_until + 1100000;
        held_count = 0;
        running = 0;
        pthread_mutex_unlock(&lock);
        finish("close fails");
        return answer_playing;
    }
    /* The device's thread stays. It can still mark blocks kept from an earlier failed close. */
    pthread_mutex_lock(&lock);
    running = 0;
    pthread_mutex_unlock(&lock);
    finish("close");
    return 0;
}

/* Simulates the four component library calls and three objects used to
   find the default device's speakers. The caller gets the device list,
   asks for its default device and opens that device's audio client.
   The client allocates the mix format. The caller must free it with
   the library's stand_in_free call.

   Each object's first word points to its table of calls. Each call takes
   the object as its first argument. The first three calls request another
   interface, add a reference and release a reference. This library
   refuses requests for another interface. At the end of the query,
   stand_in_let_go reports how many objects still have references and
   how many formats the caller has yet to free. */
#define not_implemented ((long)0x80004001)
#define allocation_failed ((long)0x8007000e)
#define device_missing ((long)0x80070490)

struct stand_in_object { void **calls; long references; const char *what; };
static long objects_alive, formats_out;

static void id_text(char *out, size_t size, const struct component_id *id)
{
    snprintf(out, size, "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x", id->first,
             id->second, id->third, id->rest[0], id->rest[1], id->rest[2], id->rest[3], id->rest[4], id->rest[5],
             id->rest[6], id->rest[7]);
}

static long __stdcall object_query_interface(struct stand_in_object *self, const struct component_id *id,
                                              void **out)
{
    (void)self;
    (void)id;
    *out = NULL;
    return com_no_interface;
}

static unsigned long __stdcall object_add_ref(struct stand_in_object *self)
{
    return (unsigned long)++self->references;
}

static unsigned long __stdcall object_release(struct stand_in_object *self)
{
    char line[64];
    long left = --self->references;
    snprintf(line, sizeof(line), "release %s %ld", self->what, left);
    log_speaker_step(line);
    if (!left)
        --objects_alive;
    return (unsigned long)(left < 0 ? 0 : left);
}

static long __stdcall unsupported_call(struct stand_in_object *self)
{
    (void)self;
    return not_implemented;
}

/* Keep the method slots independent of output_windows.c to check which methods it calls. */
enum { call_query_interface = 0, call_add_ref = 1 };
enum { call_default_device = 4, list_call_count = 8 };
enum { call_activate = 3, device_call_count = 7 };
enum { call_mix_format = 8, client_call_count = 15 };
static void *client_calls[client_call_count], *device_calls[device_call_count], *list_calls[list_call_count];
static struct stand_in_object list_object = {list_calls, 0, "list"}, device_object = {device_calls, 0, "device"},
                              client_object = {client_calls, 0, "client"};

static void *given(struct stand_in_object *object)
{
    object->references = 1;
    ++objects_alive;
    return object;
}

/* Returns the device's mix format in memory the caller must free.
   In "CHANNELS:MASK", a nonzero hexadecimal speaker mask selects the
   extended format. A zero or missing mask selects the plain format.
   With no setting, the device reports the stereo pair with mask 3. */
static long __stdcall client_mix_format(struct stand_in_object *self, void **format)
{
    const char *setting = speakers_setting();
    unsigned channels = 2;
    unsigned long mask = 3;
    (void)self;
    if (setting) {
        char *end;
        channels = (unsigned)strtoul(setting, &end, 10);
        mask = *end == ':' ? strtoul(end + 1, NULL, 16) : 0;
    }
    enum { tag_offset = 0, channels_offset = 2, rate_offset = 4, sample_bits_offset = 14,
           extension_size_offset = 16, valid_bits_offset = plain_bytes, speaker_mask_offset = valid_bits_offset + 2 };
    unsigned char *bytes = calloc(1, mix_format_bytes);
    if (!bytes)
        return allocation_failed;
    unsigned tag = mask ? extended_tag : pcm_tag;
    bytes[tag_offset] = (unsigned char)tag;
    bytes[tag_offset + 1] = (unsigned char)(tag >> 8);
    bytes[channels_offset] = (unsigned char)channels;
    sound_put_le32(bytes + rate_offset, rate);
    bytes[sample_bits_offset] = 32;
    if (mask) {
        bytes[extension_size_offset] = extension_bytes;
        bytes[valid_bits_offset] = bytes[sample_bits_offset];
        sound_put_le32(bytes + speaker_mask_offset, mask);
    }
    ++formats_out;
    *format = bytes;
    log_speaker_step("mix format");
    return 0;
}

static long __stdcall device_activate(struct stand_in_object *self, const struct component_id *id,
                                      unsigned long places, void *settings, void **out)
{
    char line[128], text[48];
    (void)self;
    id_text(text, sizeof(text), id);
    snprintf(line, sizeof(line), "activate %s %lu %s", text, places, settings ? "settings" : "-");
    log_speaker_step(line);
    *out = given(&client_object);
    return 0;
}

static long __stdcall list_default(struct stand_in_object *self, int flow, int role, void **out)
{
    const char *setting = speakers_setting();
    char line[64];
    (void)self;
    snprintf(line, sizeof(line), "default device %d %d", flow, role);
    log_speaker_step(line);
    if (setting && !strcmp(setting, "none")) {
        *out = NULL;
        return device_missing;
    }
    *out = given(&device_object);
    return 0;
}

/* Fill a component's common calls and reject every other call by default. */
static void fill_table(void **calls, size_t count)
{
    calls[call_query_interface] = (void *)object_query_interface;
    calls[call_add_ref] = (void *)object_add_ref;
    calls[call_release] = (void *)object_release;
    for (size_t i = call_release + 1; i < count; ++i)
        calls[i] = (void *)unsupported_call;
}

static void stand_in_tables(void)
{
    fill_table(list_calls, list_call_count);
    fill_table(device_calls, device_call_count);
    fill_table(client_calls, client_call_count);
    list_calls[call_default_device] = (void *)list_default;
    device_calls[call_activate] = (void *)device_activate;
    client_calls[call_mix_format] = (void *)client_mix_format;
}

long __stdcall stand_in_setup(void *reserved, unsigned long model)
{
    char line[64];
    snprintf(line, sizeof(line), "setup %s %lu", reserved ? "reserved" : "-", model);
    log_speaker_step(line);
    objects_alive = formats_out = 0;
    stand_in_tables();
    return 0;
}

void __stdcall stand_in_let_go(void)
{
    char line[64];
    snprintf(line, sizeof(line), "let go: %ld objects, %ld formats left", objects_alive, formats_out);
    log_speaker_step(line);
}

long __stdcall stand_in_make(const struct component_id *kind_of, void *outer, unsigned long places,
                             const struct component_id *wanted, void **out)
{
    const char *setting = speakers_setting();
    char line[160], first[48], second[48];
    id_text(first, sizeof(first), kind_of);
    id_text(second, sizeof(second), wanted);
    snprintf(line, sizeof(line), "make %s %s %lu %s", first, second, places, outer ? "outer" : "-");
    log_speaker_step(line);
    if (setting && !strcmp(setting, "fail")) {
        *out = NULL;
        return com_failed;
    }
    *out = given(&list_object);
    return 0;
}

void __stdcall stand_in_free(void *memory)
{
    log_speaker_step("free format");
    if (memory)
        --formats_out;
    free(memory);
}

#ifdef SOUND_SEARCH
/* Run the device on the search clock instead of starting another thread.
   Keep the system's 32-bit fields even on a 64-bit Linux test host. */
#include "../runtime/host_paths.h"
#define long int
#include "../runtime/host_wave.h"
#undef long

void wave_tick(void)
{
    while (running && !stop_playing && held_count && !paused && port_monotonic_us() >= due[0]) {
        mark_done(held[0]);
        --held_count;
        memmove(held, held + 1, held_count * sizeof(*held));
        memmove(due, due + 1, held_count * sizeof(*due));
    }
}

int wave_running(void) { return running; }

const struct port_wave_calls *port_host_wave_calls(const char *name)
{
    (void)name;
    player_started = 1;
    static const struct port_wave_calls table = {
        .output = 1, .out_open = (void *)stand_in_open, .out_prepare = (void *)stand_in_prepare,
        .out_write = (void *)stand_in_write, .out_reset = stand_in_reset,
        .out_unprepare = (void *)stand_in_unprepare, .out_close = stand_in_close,
        .out_pause = stand_in_pause, .out_restart = stand_in_restart, .out_position = (void *)stand_in_position
    };
    return &table;
}
#endif
