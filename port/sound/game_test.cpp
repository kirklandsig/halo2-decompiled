/* Tests the game's own sound driver on the device from start-up through
   shutdown. Start with main. It uses the real clock to test the impulse
   the driver writes and plays, the cached streams and the music decoder.
   It then switches to the test clock for mono and stereo ADPCM playback.
   The driver does its work once per frame.

   With no arguments, the test also reuses two channels for 90,000 game ticks.
   With a word on the command line, it skips that test and prints the frame
   ranges of the recorded sounds for test_reference.py. */
#include "checks.h"
#include "../compat/symbol_names.h"
#include "static_memory_pool_state.h"
#include "globals.h"
#include "sound_driver.h"
#include "sound_driver_initialization.h"
#include "sound_effects_image.h"
#include "network_voice.h"
#include "physical_memory.h"
#include "tag_data.h"

struct s_looping_impulse_parameters {
    short index, mixbin;
    dword unused;
    const s_tag_data *curve;
    long identifier;
};
void sound_driver_dispose();
void sound_driver_begin_frame();
void sound_driver_pause_impulses();
void sound_driver_resume_impulses();
void __stdcall sound_driver_trigger_impulse(const s_looping_impulse_parameters *);
void sound_wma_allocate_packets(s_sound_wma_codec_view *codec);
void sound_driver_apply_effect_blocks(dword size, const dword *data);

/* Storage normally installed by the surrounding game's startup. */
s_static_memory_pool g_static_memory_pool;
s_bink_sound_settings *g_sound_driver_globals;
void *g_sound_driver_static_block;
bool g_sound_driver_static_block_used;
s_physical_memory_globals g_physical_memory_stages;
static vector3f forward = {{1, 0, 0}}, up = {{0, 0, 1}};
vector3f *g_real_math_forward3d = &forward, *g_real_math_up3d = &up;
static byte pool[0x10000];
static byte cached_samples[3 * 4096];
static s_sound_cache_entry entries[3];
static s_sound_cache_page pages[3];
static s_record_pool entry_pool, page_pool;
static s_sound_cache_allocator cache;

/* Cache pages in this test are already resident. These three calls belong
   to the miss path that loads a page from a map. */
long __stdcall physical_memory_allocator_reserve(s_page_cache_allocator *, long, long) { __builtin_trap(); }
long datum_new_at_index_with_salt(s_record_pool *, long) { __builtin_trap(); }
long cache_file_queue_location_read(dword, long, void *, dword *, bool *, long, long) { __builtin_trap(); }

/* The frame pump may restart network voice after a processor reset. The
   native device holds the reset counter at zero. Fail if that path runs. */
extern "C" void __cdecl unexpected_reset() __asm__("__wrap_?sound_effects_reload_image@@Y" PORT_CC("I") "XXZ");
extern "C" void __cdecl unexpected_reset() { __builtin_trap(); }

static void cache_setup()
{
    entry_pool.data = (byte *)entries;
    page_pool.data = (byte *)pages;
    cache.pages = &page_pool;
    cache.page_shift = 12;
    g_sound_cache_entries = &entry_pool;
    g_sound_cache_memory = (dword)cached_samples;
    g_sound_cache_allocator = &cache;
    for (long i = 0; i < 3; ++i) {
        pages[i].offset = i;
        entries[i].read_finished = 1;
    }
}

static bool stream_drained(s_sound_stream *stream)
{
    DWORD start = GetTickCount();
    do {
        sound_driver_begin_frame();
        if (!stream->state)
            return true;
        Sleep(2);
    } while (GetTickCount() - start < 3000);
    return false;
}

static void impulse_playback(s_sound_driver_globals *driver, bool capture)
{
    LPDIRECTSOUNDBUFFER b = driver->impulse_buffers[0];
    CHECK(test.impulse, b && buffer_status(b) == DSBSTATUS_PLAYING);
    sound_driver_pause_impulses();
    CHECK(test.impulse, !buffer_status(b) && !buffer_status(driver->impulse_buffers[1]));
    sound_driver_resume_impulses();

    struct { byte type, flags, curves[2]; real low, high; dword unused[2]; } identity = {};
    identity.high = 1.0f;
    s_tag_data curve = {sizeof(identity), (byte *)&identity};
    s_looping_impulse_parameters params = {0, 14, 0, &curve, 27};
    sound_driver_trigger_impulse(&params);
    void *data;
    DWORD size;
    IDirectSoundBuffer_Lock(b, 0, 1000, &data, &size, NULL, NULL, 0);
    CHECK(test.impulse, driver->impulse_ids[0] == 27 && size == 1000 &&
          ((byte *)data)[0] == 0 && ((byte *)data)[500] == 128 && ((byte *)data)[999] == 255);
    CHECK(test.impulse, (byte *)data >= pool && (byte *)data + size <= pool + sizeof(pool));
    DWORD initial = test_cursor(b), start = GetTickCount();
    do {
        Sleep(2);
        sound_driver_begin_frame();
    } while (test_cursor(b) == initial && GetTickCount() - start < 2000);
    CHECK(test.impulse, buffer_status(b) == DSBSTATUS_PLAYING && test_cursor(b) != initial);
    if (capture) {
        DWORD begin = test_mix_frame();
        Sleep(1030);
        sound_driver_begin_frame();
        printf("IMPULSE %lu %lu\n", begin, test_mix_frame());
    }
}

/* Queues both chunks while paused so neither can finish before the test inspects or flushes them. */
static void queue_paused_chunks(s_sound_stream *channel, s_sound_chunk *first, s_sound_chunk *second)
{
    channel->stream->Pause(DSSTREAMPAUSE_PAUSE);
    sound_stream_add_chunk(channel, first);
    sound_stream_add_chunk(channel, second);
    sound_stream_update(channel);
}

static void cached_stream(s_sound_stream *channel)
{
    s_sound_chunk first = {0, 3600, 0}, second = {0, 1800, 1};
    queue_paused_chunks(channel, &first, &second);
    CHECK(test.cached_stream, channel->state == _sound_stream_two_chunks &&
          channel->chunk_count == 2 && channel->started_count == 2);
    CHECK(test.cached_stream, entries[0].reference_count == 1 && entries[1].reference_count == 1 &&
          entries[0].lock_count == 1 && entries[1].lock_count == 1);
    CHECK(test.cached_stream, stream_status(channel->stream) == DSSTREAMSTATUS_PAUSED);
    channel->stream->Pause(DSSTREAMPAUSE_RESUME);
    CHECK(test.cached_stream, stream_drained(channel) && channel->chunk_count == 0 && channel->started_count == 0);
    CHECK(test.cached_stream, !entries[0].reference_count && !entries[1].reference_count &&
          !entries[0].lock_count && !entries[1].lock_count);

    queue_paused_chunks(channel, &first, &second);
    sound_stream_set_envelope(channel, 0.0f, 0.1f);
    sound_stream_flush(channel);
    CHECK(test.cached_flush, channel->flushing && !(stream_status(channel->stream) & DSSTREAMSTATUS_PAUSED));
    CHECK(test.cached_flush, stream_drained(channel) && !channel->flushing &&
          !entries[0].lock_count && !entries[1].lock_count && !entries[0].reference_count && !entries[1].reference_count);
}

/* Exercise the mono and stereo cache streams with synthetic blocks. Each
   packet spans cache pages and changes its predictors halfway through. */
static void cached_adpcm(s_sound_stream *channel, unsigned channels, bool capture)
{
    const unsigned blocks = 144, block_size = adpcm_bytes_per_channel * channels;
    memset(cached_samples, 0, blocks * block_size);
    for (unsigned i = 0; i < blocks; ++i) {
        byte *block = cached_samples + i * block_size;
        short left = i < blocks / 2 ? 4096 : -8192;
        memcpy(block, &left, sizeof(left));
        if (channels == 2) {
            short right = i < blocks / 2 ? -2048 : 1024;
            memcpy(block + 4, &right, sizeof(right));
        }
    }

    DWORD begin = test_mix_frame();
    s_sound_chunk chunk = {0, blocks * block_size, 0};
    sound_stream_add_chunk(channel, &chunk);
    sound_stream_update(channel);
    CHECK(test.cached_packet, channel->started_count == 1 && entries[0].lock_count == 1 &&
          entries[0].reference_count == 1);
    test_advance(200);
    sound_driver_begin_frame();
    CHECK(test.cached_packet, channel->chunk_count == 1 && entries[0].reference_count == 1 &&
          entries[0].lock_count == 1);
    test_advance(15);
    sound_driver_begin_frame();
    CHECK(test.cached_packet, !channel->chunk_count && !channel->started_count &&
          !entries[0].reference_count && !entries[0].lock_count);
    if (capture)
        printf("CACHED %u %lu %lu\n", channels, begin, test_mix_frame());
}

/* Tests whether two channels can be reused every eight ticks for 90,000 game
   ticks. One drains its last packet. The other receives a release while its
   second packet is still queued.
   Returns true if both start and stop every time, all cache locks and references
   clear between uses, and the mixer produces the expected number of frames.
   The longest runs must take one tick and four ticks respectively. */
static bool repeated_stream_endings(s_sound_stream *channels)
{
    const unsigned ticks = 90000, period = 8, ticks_per_second = 30;
    const unsigned first_frame = test_mix_frame();
    s_sound_chunk natural = {0, 288, 0};
    s_sound_chunk released[] = {{0, 3600, 1}, {0, 3600, 2}};
    unsigned starts[2] = {}, stops[2] = {}, longest[2] = {};
    for (unsigned base = 0; base < ticks; base += period) {
        sound_stream_add_chunk(&channels[0], &natural);
        sound_stream_set_envelope(&channels[1], 0.0f, 0.1f);
        sound_stream_add_chunk(&channels[1], &released[0]);
        sound_stream_add_chunk(&channels[1], &released[1]);
        bool active[2] = {true, true};
        for (unsigned i = 0; i < 2; ++i) {
            sound_stream_update(&channels[i]);
            if (!channels[i].state || channels[i].started_count != (i == 0 ? 1 : 2))
                return false;
            ++starts[i];
        }
        for (unsigned step = 0; step < period; ++step) {
            if (step == 1) {
                sound_stream_flush(&channels[1]);
                if (!channels[1].flushing)
                    return false;
            }
            unsigned tick = base + step;
            test_advance((tick + 1) * 1000 / ticks_per_second - tick * 1000 / ticks_per_second);
            sound_driver_begin_frame();
            for (unsigned i = 0; i < 2; ++i) {
                const s_sound_stream &channel = channels[i];
                if (active[i] && !channel.state && !channel.chunk_count &&
                    !channel.started_count && !channel.flushing) {
                    active[i] = false;
                    ++stops[i];
                    if (step + 1 > longest[i])
                        longest[i] = step + 1;
                }
            }
        }
        if (active[0] || active[1])
            return false;
        for (unsigned i = 0; i < 3; ++i)
            if (entries[i].lock_count || entries[i].reference_count)
                return false;
    }
    unsigned frames = test_mix_frame() - first_frame;
    printf("LIFETIMES ticks %u frames %u natural %u %u released %u %u longest %u %u\n",
           ticks, frames, starts[0], stops[0], starts[1], stops[1], longest[0], longest[1]);
    return frames == ticks * (48000 / ticks_per_second) && stops[0] == ticks / period && stops[1] == ticks / period &&
           longest[0] == 1 && longest[1] == 4;
}

static void decoded_stream(s_sound_stream *channel)
{
    const long base = 0x61000, bytes = k_wma_packet_count * k_wma_packet_size;
    XPhysicalAlloc(bytes, base, 0, PAGE_READWRITE);
    g_physical_memory_stages.stage_bottoms[0] = base;
    g_physical_memory_stages.stage_tops[0] = base + bytes;
    sound_wma_allocate_packets(SOUND_WMA_CODEC);
    byte *decoded = (byte *)(base | 0x80000000ul);
    memset(decoded, 0x7f, bytes);
    s_sound_chunk chunk = {0, 31, 2};
    sound_stream_add_chunk(channel, &chunk);
    sound_stream_update(channel);
    CHECK(test.decoded_stream, !decoded[0] && !decoded[k_wma_packet_size - 1] && decoded[k_wma_packet_size] == 0x7f &&
          channel->started_count == 1 && entries[2].lock_count == 1);
    sound_stream_update(channel);
    CHECK(test.decoded_stream, !entries[2].lock_count && !entries[2].reference_count && !channel->chunk_count);
    CHECK(test.decoded_stream, stream_drained(channel));
    MmFreeContiguousMemory(decoded);
}

int main(int argc, char **)
{
    test_real_clock();
    g_static_memory_pool.base = (dword)pool;
    cache_setup();
    s_sound_driver_counts counts = {{40, 41, 1}, {36, 0, 36, 0, 1, 0}, 51};
    bool started = sound_driver_initialize(&counts);
    CHECK(test.driver, started && g_sound_driver_globals);
    if (!started) return finish();
    s_sound_driver_globals *driver = SOUND_DRIVER_GLOBALS;
    CHECK(test.driver, driver->is_initialized && !driver->surround && driver->channel_count == 82 &&
          driver->standard_voice_count == 51 && driver->voice_count == 52 && test_stream_count() == 82);
    CHECK(test.driver, g_sound_effects_image &&
          g_sound_effects_image->description->dwEffectCount == k_image_effect_count &&
          driver->effects && test_buffer_count() == 68 && g_static_memory_pool.size < (long)sizeof(pool));
    CHECK(IDirectSound_CreateSoundStream, test_stream_flags(driver->channels[0].stream) == 0x20000000);
    const DWORD effect = _image_effect_front_left, offset = 0x20, byte_count = sizeof(DWORD);
    DWORD block[] = {0, 1ul << effect, 0, (byte_count << 16) | offset, 0x31570246};
    sound_driver_apply_effect_blocks(sizeof(block), block);
    DWORD readback;
    IDirectSound_GetEffectData(driver->direct_sound, effect, offset, &readback, byte_count);
    const byte *state = (const byte *)g_sound_effects_image->description->aEffectMaps[effect].lpvStateSegment;
    CHECK(test.effects, readback == block[4] && *(const DWORD *)(state + offset) == readback);
    impulse_playback(driver, argc > 1);
    cached_stream(&driver->channels[0]);
    decoded_stream(&driver->channels[driver->first_channel[_sound_channel_type_wma]]);
    sound_driver_pause_impulses();
    test_clock(0);
    sound_driver_begin_frame();
    cached_adpcm(&driver->channels[driver->first_channel[_sound_channel_type_stereo]], 2, argc > 1);
    cached_adpcm(&driver->channels[driver->first_channel[_sound_channel_type_mono] + 1], 1, argc > 1);
    if (argc == 1)
        CHECK(test.long_lifetimes, repeated_stream_endings(driver->channels));
    sound_driver_dispose();
    CHECK(test.shutdown, !driver->is_initialized && !driver->direct_sound && !driver->channel_count &&
          !test_device_references() && !test_buffer_count() && !test_stream_count());
    return finish();
}
