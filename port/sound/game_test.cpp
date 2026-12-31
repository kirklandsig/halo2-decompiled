/* Tests the game's own sound driver on the device from start-up through
   shutdown. Start with main. It uses the real clock to test the impulse,
   the cached streams and the music decoder. An impulse is a sound effect's
   curve, which the driver writes into a looping buffer and plays as a sound.
   It then switches to the test clock for mono and stereo ADPCM playback.
   The driver does its work once per frame.

   With no arguments, the test also reuses two channels for 90,000 game ticks.
   With a word on the command line, it skips that test and prints the frame
   ranges of the recorded sounds for test_reference.py. */
#include "checks.h"
#include "../compat/symbol_names.h"
#include "static_memory_pool_state.h"
#include "globals.h"
#include "sound_mixbins.h"
#include "sound_driver.h"
#include "sound_driver_channels.h"
#include "sound_driver_initialization.h"
#include "sound_effect_impulses.h"
#include "sound_effects_image.h"
#include "network_voice.h"
#include "physical_memory.h"
#include "tag_data.h"

void sound_wma_allocate_packets(s_sound_wma_codec_view *codec);

/* Storage normally installed by the surrounding game's startup. */
s_static_memory_pool g_static_memory_pool;
s_bink_sound_settings *g_sound_driver_globals;
void *g_sound_driver_static_block;
bool g_sound_driver_static_block_used;
s_physical_memory_globals g_physical_memory_stages;
static vector3f forward = {{1, 0, 0}}, up = {{0, 0, 1}};
vector3f *g_real_math_forward3d = &forward, *g_real_math_up3d = &up;
static byte pool[0x10000];
enum { cache_pages = 3, page_shift = 12, page_bytes = 1 << page_shift };
static byte cached_samples[cache_pages * page_bytes];
static s_sound_cache_entry entries[cache_pages];
static s_sound_cache_page pages[cache_pages];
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
    cache.page_shift = page_shift;
    g_sound_cache_entries = &entry_pool;
    g_sound_cache_memory = (dword)cached_samples;
    g_sound_cache_allocator = &cache;
    for (long i = 0; i < cache_pages; ++i) {
        pages[i].offset = i;
        entries[i].read_finished = 1;
    }
}

enum { poll_interval_ms = 2, stream_drain_limit_ms = 3000, impulse_cursor_limit_ms = 2000 };

/* Run the driver until the stream becomes idle. Return false if the wait times out. */
static bool wait_for_stream_to_drain(s_sound_stream *stream)
{
    DWORD start = GetTickCount();
    do {
        sound_driver_begin_frame();
        if (!stream->state)
            return true;
        Sleep(poll_interval_ms);
    } while (GetTickCount() - start < stream_drain_limit_ms);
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
    s_looping_impulse_parameters params = {0, _mixbin_impulse, 0, &curve, 27};
    sound_driver_trigger_impulse(&params);
    void *data;
    DWORD size;
    enum { samples = k_sound_driver_impulse_buffer_size }; /* one byte per sample */
    IDirectSoundBuffer_Lock(b, 0, samples, &data, &size, NULL, NULL, 0);
    CHECK(test.impulse, driver->impulse_ids[0] == 27 && size == samples &&
          ((byte *)data)[0] == 0 && ((byte *)data)[samples / 2] == 128 && ((byte *)data)[samples - 1] == 255);
    CHECK(test.impulse, (byte *)data >= pool && (byte *)data + size <= pool + sizeof(pool));
    DWORD initial = test_cursor(b), start = GetTickCount();
    do {
        Sleep(poll_interval_ms);
        sound_driver_begin_frame();
    } while (test_cursor(b) == initial && GetTickCount() - start < impulse_cursor_limit_ms);
    CHECK(test.impulse, buffer_status(b) == DSBSTATUS_PLAYING && test_cursor(b) != initial);
    if (capture) {
        DWORD begin = test_mix_frame();
        Sleep(1030); /* the curve lasts a second, and test_reference.py needs a full one */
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

/* Return true when neither of the two queued chunks has a cache lock or reference left. */
static bool cache_entries_free()
{
    return !entries[0].lock_count && !entries[0].reference_count &&
           !entries[1].lock_count && !entries[1].reference_count;
}

/* Plays two cached chunks to their end, then the same two again and cuts them off with a flush.
   Either way the cache entries must be free afterward. A chunk is written here as its offset in the
   file, its size in bytes and its cache entry. */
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
    CHECK(test.cached_stream, wait_for_stream_to_drain(channel) &&
          channel->chunk_count == 0 && channel->started_count == 0);
    CHECK(test.cached_stream, cache_entries_free());

    queue_paused_chunks(channel, &first, &second);
    sound_stream_set_envelope(channel, 0.0f, 0.1f);
    sound_stream_flush(channel);
    CHECK(test.cached_flush, channel->flushing && !(stream_status(channel->stream) & DSSTREAMSTATUS_PAUSED));
    CHECK(test.cached_flush, wait_for_stream_to_drain(channel) && !channel->flushing && cache_entries_free());

    /* A chunk too short for even a header still owes the cache a callback.
       Put it behind a playing packet, then try an empty one on its own. */
    second.size_flags = 1;
    queue_paused_chunks(channel, &first, &second);
    channel->stream->Pause(DSSTREAMPAUSE_RESUME);
    CHECK(test.short_chunk, wait_for_stream_to_drain(channel) && cache_entries_free());
    first.size_flags = 0;
    sound_stream_add_chunk(channel, &first);
    sound_stream_update(channel);
    sound_driver_begin_frame();
    CHECK(test.empty_chunk, !channel->state && !channel->started_count && !channel->chunk_count && cache_entries_free());
}

/* Exercise the mono and stereo cache streams with synthetic blocks. Each
   packet spans cache pages and changes its predictors halfway through. */
static void cached_adpcm(s_sound_stream *channel, unsigned channels, bool capture)
{
    enum { adpcm_channel_header_bytes = 4 };
    const unsigned blocks = 144, block_size = adpcm_bytes_per_channel * channels;
    memset(cached_samples, 0, blocks * block_size);
    for (unsigned i = 0; i < blocks; ++i) {
        byte *block = cached_samples + i * block_size;
        short left = i < blocks / 2 ? 4096 : -8192;
        memcpy(block, &left, sizeof(left));
        if (channels == 2) {
            short right = i < blocks / 2 ? -2048 : 1024;
            memcpy(block + adpcm_channel_header_bytes, &right, sizeof(right));
        }
    }

    DWORD begin = test_mix_frame();
    s_sound_chunk chunk = {0, blocks * block_size, 0};
    sound_stream_add_chunk(channel, &chunk);
    sound_stream_update(channel);
    CHECK(test.cached_packet, channel->started_count == 1 && entries[0].lock_count == 1 &&
          entries[0].reference_count == 1);
    /* The packet lasts just under 209 ms. Check its cache lock on both sides of the end. */
    enum { before_end_ms = 200, after_end_ms = 215, rate = 44100 };
    const unsigned packet_frames = blocks * adpcm_frames_per_block;
    static_assert(before_end_ms * rate < packet_frames * 1000 && packet_frames * 1000 < after_end_ms * rate,
                  "the two checks must bracket the packet end");
    test_advance(before_end_ms);
    sound_driver_begin_frame();
    CHECK(test.cached_packet, channel->chunk_count == 1 && entries[0].reference_count == 1 &&
          entries[0].lock_count == 1);
    test_advance(after_end_ms - before_end_ms);
    sound_driver_begin_frame();
    CHECK(test.cached_packet, !channel->chunk_count && !channel->started_count &&
          !entries[0].reference_count && !entries[0].lock_count);
    if (capture)
        printf("CACHED %u %lu %lu\n", channels, begin, test_mix_frame());
}

/* As in sound_voice_restart_stream, requeue the current chunk while
   the pause fade is still running. From block three there are seven
   blocks left, 448 samples at 44,100 Hz, between 10 and 11 ms. */
static void resume_chunk(s_sound_stream *channel)
{
    s_sound_chunk chunk = {0, 10 * adpcm_bytes_per_channel, 0};
    sound_stream_add_chunk(channel, &chunk);
    sound_stream_update(channel);
    test_advance(5);
    sound_stream_reset(channel);
    CHECK(test.pause_fade, channel->flushing && entries[0].reference_count == 1);
    sound_driver_reset_channel(0, 3 * adpcm_bytes_per_channel);
    CHECK(test.pause_halt, cache_entries_free());
    sound_stream_add_chunk(channel, &chunk);
    sound_stream_update(channel);
    test_advance(10);
    sound_driver_begin_frame();
    CHECK(test.resume_chunk, channel->started_count == 1 && !channel->offset);
    test_advance(1);
    sound_driver_begin_frame();
    CHECK(test.resume_chunk, !channel->state && cache_entries_free());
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
        for (unsigned i = 0; i < cache_pages; ++i)
            if (entries[i].lock_count || entries[i].reference_count)
                return false;
    }
    unsigned frames = test_mix_frame() - first_frame;
    printf("LIFETIMES ticks %u frames %u natural %u %u released %u %u longest %u %u\n",
           ticks, frames, starts[0], stops[0], starts[1], stops[1], longest[0], longest[1]);
    return frames == ticks * (48000 / ticks_per_second) && stops[0] == ticks / period && stops[1] == ticks / period &&
           longest[0] == 1 && longest[1] == 4;
}

/* Gives the music decoder a chunk of 31 bytes that is no music file. The decoder turns such input
   into silence (music.c), so the first packet must be zeros to its last byte and the second must stay
   untouched. The next update finds the end and must give the cache entry back. */
static void decoded_stream(s_sound_stream *channel)
{
    const long physical_start = 0x61000, bytes = k_wma_packet_count * k_wma_packet_size;
    const dword physical_address_mask = 0x80000000ul;
    XPhysicalAlloc(bytes, physical_start, 0, PAGE_READWRITE);
    g_physical_memory_stages.stage_bottoms[0] = physical_start;
    g_physical_memory_stages.stage_tops[0] = physical_start + bytes;
    sound_wma_allocate_packets(SOUND_WMA_CODEC);
    byte *decoded = (byte *)(physical_start | physical_address_mask);
    memset(decoded, 0x7f, bytes);
    s_sound_chunk chunk = {0, 31, 2};
    sound_stream_add_chunk(channel, &chunk);
    sound_stream_update(channel);
    CHECK(test.decoded_stream, !decoded[0] && !decoded[k_wma_packet_size - 1] && decoded[k_wma_packet_size] == 0x7f &&
          channel->started_count == 1 && entries[2].lock_count == 1);
    sound_stream_update(channel);
    CHECK(test.decoded_stream, !entries[2].lock_count && !entries[2].reference_count && !channel->chunk_count);
    CHECK(test.decoded_stream, wait_for_stream_to_drain(channel));
    MmFreeContiguousMemory(decoded);
}

int main(int argc, char **)
{
    test_real_clock();
    g_static_memory_pool.base = (dword)pool;
    cache_setup();
    /* As in sound_system_initialize, each voice count occupies two bytes, low byte first. */
    enum { mono_channels = 40, stereo_channels = 41, wma_channels = 1,
           mono_voices = 36, stereo_voices = 36, wma_voices = 1 };
    s_sound_driver_counts counts = {
        {mono_channels, stereo_channels, wma_channels},
        {mono_voices, 0, stereo_voices, 0, wma_voices, 0},
        k_sound_driver_standard_voice_count
    };
    bool started = sound_driver_initialize(&counts);
    CHECK(test.driver, started && g_sound_driver_globals);
    if (!started) return finish();
    s_sound_driver_globals *driver = SOUND_DRIVER_GLOBALS;
    /* The effects image adds one submix voice. Each send gets both a plain and a spatial buffer. */
    enum { channels = mono_channels + stereo_channels + wma_channels,
           voices = k_sound_driver_standard_voice_count + 1,
           send_buffers = 2 * k_sound_effect_send_count,
           reverb_buffers = k_sound_driver_reverb_count * k_reverb_output_count,
           buffers = voices + send_buffers + reverb_buffers + k_sound_driver_impulse_count };
    CHECK(test.driver, driver->is_initialized && !driver->surround && driver->channel_count == channels &&
          driver->standard_voice_count == k_sound_driver_standard_voice_count && driver->voice_count == voices &&
          test_stream_count() == channels);
    CHECK(test.driver, g_sound_effects_image &&
          g_sound_effects_image->description->dwEffectCount == k_image_effect_count &&
          driver->effects && test_buffer_count() == buffers && g_static_memory_pool.size < (long)sizeof(pool));
    enum { expected_stream_flags = 0x20000000 };
    CHECK(IDirectSound_CreateSoundStream, test_stream_flags(driver->channels[0].stream) == expected_stream_flags);
    const DWORD effect = _image_effect_front_left, offset = 0x20, byte_count = sizeof(DWORD);
    /* The driver walks the payload by byte size, so the component count can stay zero. */
    const DWORD component_count = 0, effect_mask = 1ul << effect, flags = 0;
    const DWORD size_and_offset = (byte_count << 16) | offset, test_value = 0x31570246;
    DWORD block[] = {component_count, effect_mask, flags, size_and_offset, test_value};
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
    if (argc == 1) {
        resume_chunk(&driver->channels[0]);
        CHECK(test.long_lifetimes, repeated_stream_endings(driver->channels));
    }
    sound_driver_dispose();
    CHECK(test.shutdown, !driver->is_initialized && !driver->direct_sound && !driver->channel_count &&
          !test_device_references() && !test_buffer_count() && !test_stream_count());
    return finish();
}
