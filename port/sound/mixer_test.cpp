/* Tests the mixer with short sounds on an exact clock. Start at main for
   the sequence of tests and at advance and render for how the clock moves.
   The tests cover formats, loops and pauses, levels and bins, successive
   packets, a timed flush, sound positions and a sum that is too loud.
   SPAN names each stretch of frames and gives its first frame and length.
   test_reference.py works out the expected samples. The tests use the
   game's own calls and CHECK judges their answers.

     mixer_test              all of it, in one recording
     mixer_test host         opens the device, renders 481 silent frames
                             (10 ms plus one frame) and releases the device.
                             HOST gives the number of attempts to load
                             PulseAudio's library and whether an output is open.
     mixer_test cut [samples] the program ends at once with the device there, as
                             if it was ended from outside; with a second word
                             after some sound */
#include "checks.h"
#include "sound_mixbins.h"
#include <string.h>

extern "C" void __cdecl _Exit(int);

static DWORD frame; /* where the test clock is */
static LPDIRECTSOUND device;

/* Prints the span NAME and advances the test clock by COUNT frames.
   The frames wait for a call that mixes them. A pause mixes even a
   partial step. A volume change mixes the pending frames first if at least
   sound_step_frames are due or a flush without a release is pending.
   Otherwise the pending frames use the new volume. Setting the same volume mixes nothing. */
static void advance(const char *name, unsigned count)
{
    printf("SPAN %s %lu %u\n", name, frame, count);
    frame += count;
    test_at_frame(frame);
}

/* Advances the clock by COUNT frames under the span NAME and calls
   DirectSoundDoWork to render them and report completed packets to the game. */
static void render(const char *name, unsigned count)
{
    advance(name, count);
    DirectSoundDoWork();
}

static WAVEFORMATEX pcm(unsigned bits, unsigned channels, DWORD rate)
{
    WORD align = bits / 8 * channels;
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, (WORD)channels, rate, rate * align, align, (WORD)bits, 0};
    return wave;
}

static LPDIRECTSOUNDBUFFER buffer(WAVEFORMATEX *wave, void *data, unsigned bytes, DWORD flags = 0)
{
    DSBUFFERDESC desc = buffer_desc(wave, 0);
    desc.dwFlags = flags;
    LPDIRECTSOUNDBUFFER b = NULL;
    device->CreateSoundBuffer(&desc, &b, NULL);
    IDirectSoundBuffer_SetBufferData(b, data, bytes);
    return b;
}

/* Plays the SIZE bytes at DATA once from a buffer and once from a stream, COUNT
   frames each. Checks that both report the end: the buffer has stopped with its
   cursor at SIZE, and the packet has succeeded with SIZE bytes. */
static void play_both(WAVEFORMATEX *wave, BYTE *data, DWORD size, unsigned count,
                      const char *buffer_name, const char *stream_name)
{
    LPDIRECTSOUNDBUFFER b = buffer(wave, data, size);
    b->Play(0, 0, 0);
    render(buffer_name, count);
    CHECK(test.buffer_end, !buffer_status(b) && test_cursor(b) == size);
    IDirectSoundBuffer_Release(b);
    LPDIRECTSOUNDSTREAM s = open_stream(device, wave, 2);
    DWORD done = 0, status = 1;
    XMEDIAPACKET packet = {data, size, &done, &status, NULL, NULL};
    s->Process(&packet, NULL);
    render(stream_name, count);
    CHECK(test.packet_end, done == size && status == XMEDIAPACKET_STATUS_SUCCESS);
    s->Release();
}

/* Plays 8 and 16 bits and the game's compressed blocks of 64 frames, each in one
   and in two channels. The two blocks start at different levels. A compressed
   byte holds two codes of four bits. The bytes here move the sample by one for
   each code: 0x11 up in the first channel, 0x99 down in the second. */
static void formats()
{
    BYTE bytes[] = {0, 255, 128, 127, 1, 254, 11, 128, 255, 127, 0, 0};
    WAVEFORMATEX mono8 = pcm(8, 1, 48000), stereo8 = pcm(8, 2, 48000);
    WAVEFORMATEX mono16 = pcm(16, 1, 48000), stereo16 = pcm(16, 2, 48000);
    play_both(&mono8, bytes, 3, 3, "mono8_buffer", "mono8_stream");
    play_both(&stereo8, bytes, 6, 3, "stereo8_buffer", "stereo8_stream");
    play_both(&mono16, bytes, 6, 3, "mono16_buffer", "mono16_stream");
    play_both(&stereo16, bytes, 12, 3, "stereo16_buffer", "stereo16_stream");
    enum { rate = 48000, blocks_per_second = rate / adpcm_frames_per_block, blocks = 2, max_channels = 2 };
    enum { word_bytes = 4, code_words = adpcm_bytes_per_channel / word_bytes - 1,
           two_down = 0x99, two_up = 0x11 };
    for (unsigned channels = 1; channels <= max_channels; ++channels) {
        WORD align = adpcm_bytes_per_channel * channels;
        XBOXADPCMWAVEFORMAT format = {{WAVE_FORMAT_XBOX_ADPCM, (WORD)channels, rate,
                                       (DWORD)(align * blocks_per_second), align, 4, sizeof(WORD)}, adpcm_frames_per_block};
        BYTE encoded[blocks * max_channels * adpcm_bytes_per_channel] = {};
        for (unsigned index = 0; index < blocks; ++index) {
            BYTE *block = encoded + index * align;
            for (unsigned ch = 0; ch < channels; ++ch) {
                short first = (index ? 200 : 1000) * (ch ? -1 : 1);
                memcpy(block + word_bytes * ch, &first, sizeof(first));
                for (unsigned word = 0; word < code_words; ++word)
                    memset(block + word_bytes * ((word + 1) * channels + ch), ch ? two_down : two_up, word_bytes);
            }
        }
        play_both(&format.wfx, encoded, align * blocks, adpcm_frames_per_block * blocks,
                  channels == 1 ? "block1_buffer" : "block2_buffer",
                  channels == 1 ? "block1_stream" : "block2_stream");
    }
}

/* A sound at half the output's rate, where every second frame lies between two
   samples: looped, paused, resumed, stopped, and played once more from its
   second sample. Then 147 samples at 44,100 a second, which last exactly 160
   output frames. */
static void transport()
{
    WAVEFORMATEX wave = pcm(16, 1, 24000);
    short points[] = {0, 1000, 3000};
    LPDIRECTSOUNDBUFFER b = buffer(&wave, points, sizeof(points));
    b->Play(0, 0, play_looping);
    advance("loop", 7);
    IDirectSoundBuffer_Pause(b, DSBPAUSE_PAUSE);
    CHECK(test.loop_cursor, !buffer_status(b) && test_cursor(b) == 1);
    render("pause", 3);
    IDirectSoundBuffer_Pause(b, DSBPAUSE_RESUME);
    render("resume", 3);
    b->StopEx(0, 0);
    render("stopped", 2);
    IDirectSoundBuffer_SetCurrentPosition(b, 2);
    b->Play(0, 0, 0);
    render("one_shot", 6);
    CHECK(test.oneshot_cursor, !buffer_status(b) && test_cursor(b) == sizeof(points));
    IDirectSoundBuffer_Release(b);

    wave = pcm(16, 1, 44100);
    short ramp[147];
    for (unsigned i = 0; i < 147; ++i) ramp[i] = i * 128;
    b = buffer(&wave, ramp, sizeof(ramp));
    b->Play(0, 0, 0);
    render("rate44100", 160);
    CHECK(test.rate_cursor, !buffer_status(b) && test_cursor(b) == sizeof(ramp));
    IDirectSoundBuffer_Release(b);
}

/* The voice's volume, its headroom and a bin's: down to -64 dB, which is
   silence. A step of the oscillators that is due is rendered with the old
   volume before a new one, and anything less with the new one. */
static void levels()
{
    WAVEFORMATEX wave = pcm(16, 1, 48000);
    short tone[] = {20000, -20000};
    LPDIRECTSOUNDBUFFER b = buffer(&wave, tone, sizeof(tone));
    b->Play(0, 0, play_looping);
    b->SetVolume(-600);
    IDirectSoundBuffer_SetHeadroom(b, 1);
    device->SetMixBinHeadroom(1, 2);
    advance("tone", sound_step_frames);
    b->SetVolume(-6399);
    render("quiet", 2);
    b->SetVolume(-6400);
    render("floor", 2);
    b->SetVolume(-10000);
    render("mute", 2);
    advance("within_a_step", sound_step_frames - 1);
    b->SetVolume(-600);
    DirectSoundDoWork();
    IDirectSoundBuffer_Release(b);
    device->SetMixBinHeadroom(1, 0);
}

/* Tests the fold: how each bin's sound reaches the two speakers of the recording.
   First each bin alone, then lists of several as the game gives them, a send into
   another buffer's input, and a sound of two channels, whose sides take the list's
   bins in turn. */
static void folds()
{
    WAVEFORMATEX wave = pcm(16, 1, 48000);
    short value = 10000;
    LPDIRECTSOUNDBUFFER b = buffer(&wave, &value, sizeof(value));
    b->Play(0, 0, play_looping);
    DWORD indices[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, _mixbin_reverb, _mixbin_impulse, 27};
    const char *names[] = {"left", "right", "centre", "lfe", "rear_l", "rear_r", "alt_l", "alt_r",
                           "alt_rear_l", "alt_rear_r", "room_send", "impulse_send", "unconnected_submix"};
    DSMIXBINVOLUMEPAIR pair = {};
    DSMIXBINS bins = {1, &pair};
    for (unsigned i = 0; i < sizeof(indices) / sizeof(indices[0]); ++i) {
        pair.dwMixBin = indices[i];
        b->SetMixBins(&bins);
        render(names[i], 1);
    }
    /* The game's four speaker levels for a placed sound, plus a silent
       send to the rooms on bin 10. */
    DSMIXBINVOLUMEPAIR four[] = {{6, -600}, {7, -1200}, {8, -300}, {9, -6400}, {10, -6400}};
    bins = (DSMIXBINS){5, four};
    b->SetMixBins(&bins);
    render("all_four", 1);
    /* and those of a player's voice from behind on the right: the front left, its quietest, is left out */
    DSMIXBINVOLUMEPAIR behind[] = {{1, -514}, {4, -869}, {5, -225}, {2, -711}};
    bins = (DSMIXBINS){4, behind};
    b->SetMixBins(&bins);
    render("behind_right", 1);
    bins = (DSMIXBINS){1, &pair};
    DSBUFFERDESC desc = buffer_desc(NULL, 0);
    desc.dwFlags = DSBCAPS_FXIN2;
    desc.dwInputMixBin = _mixbin_first_reverb_output;
    LPDIRECTSOUNDBUFFER bus = NULL;
    device->CreateSoundBuffer(&desc, &bus, NULL);
    pair.dwMixBin = _mixbin_front_left;
    bus->SetMixBins(&bins);
    bus->SetVolume(-600);
    pair.dwMixBin = _mixbin_first_reverb_output;
    pair.lVolume = -2000;
    b->SetMixBins(&bins);
    bus->Play(0, 0, 0);
    render("return", 2);
    bus->StopEx(0, 0);
    render("return_stop", 2);
    bins.dwMixBinCount = 0;
    b->SetMixBins(&bins);
    render("empty_routes", 2);
    IDirectSoundBuffer_Release(bus);
    IDirectSoundBuffer_Release(b);

    wave = pcm(16, 2, 48000);
    short stereo[] = {4000, -1000};
    b = buffer(&wave, stereo, sizeof(stereo));
    DSMIXBINVOLUMEPAIR sends[] = {{0, 0}, {0, 0}, {1, -2000}, {1, -6400}};
    bins = (DSMIXBINS){4, sends};
    b->SetMixBins(&bins);
    b->Play(0, 0, play_looping);
    render("ordered", 2);
    pair = (DSMIXBINVOLUMEPAIR){0, -2000};
    bins = (DSMIXBINS){1, &pair};
    IDirectSoundBuffer_SetMixBinVolumes(b, &bins);
    render("ordered_levels", 2);
    IDirectSoundBuffer_Release(b);
}

/* A stream whose callback hands on the third packet as the second ends. The
   packets follow one another without a gap, also over a change of the pitch. */
struct refill_log {
    LPDIRECTSOUNDSTREAM stream;
    XMEDIAPACKET refill;
    DWORD frames[3], count;
};

static void WINAPI refill(void *context, void *token, DWORD result)
{
    refill_log *log = (refill_log *)context;
    if (!result && log->count < 3) log->frames[log->count++] = test_mix_frame();
    if (token == (HANDLE)2 && !result)
        log->stream->Process(&log->refill, NULL);
}

static void packets()
{
    WAVEFORMATEX wave = pcm(16, 1, 24000);
    refill_log log = {};
    log.stream = open_stream(device, &wave, 2, refill, &log);
    short a[] = {0, 2000}, b[] = {6000, 8000}, c[] = {-4000, -2000, 1000};
    DWORD done[3] = {}, status[3] = {};
    XMEDIAPACKET p = {a, sizeof(a), done, status, (HANDLE)1, NULL};
    log.stream->Process(&p, NULL);
    p = (XMEDIAPACKET){b, sizeof(b), done + 1, status + 1, (HANDLE)2, NULL};
    log.stream->Process(&p, NULL);
    log.refill = (XMEDIAPACKET){c, sizeof(c), done + 2, status + 2, (HANDLE)3, NULL};
    DWORD start = frame;
    render("packet_start", 3);
    CHECK(test.packet_pending, !log.count && !done[0] && status[0] == XMEDIAPACKET_STATUS_PENDING);
    render("packet_edge", 1);
    CHECK(test.packet_boundary, log.count == 1 && done[0] == sizeof(a) &&
          status[0] == XMEDIAPACKET_STATUS_SUCCESS && !done[1]);
    log.stream->SetPitch(0); /* 48,000 samples a second, whatever the sound's own rate is */
    render("pitch_and_refill", 6);
    CHECK(test.refill_frames, log.count == 3 && log.frames[0] == start + 4 &&
          log.frames[1] == start + 6 && log.frames[2] == start + 9 &&
          done[1] == sizeof(b) && done[2] == sizeof(c) &&
          status[1] == XMEDIAPACKET_STATUS_SUCCESS && status[2] == XMEDIAPACKET_STATUS_SUCCESS);
    log.stream->Release();
}

/* Packets of a frame or two at a rate above the output's, each handed on by the
   callback of the one before it: one can be over within an output frame. */
struct short_queue {
    LPDIRECTSOUNDSTREAM stream;
    XMEDIAPACKET packets[5];
    DWORD count, completed_at[5];
};

static void WINAPI refill_short(void *context, void *, DWORD result)
{
    short_queue *queue = (short_queue *)context;
    if (result || queue->count >= 5) return;
    queue->completed_at[queue->count++] = test_mix_frame();
    if (queue->count < 5)
        queue->stream->Process(&queue->packets[queue->count], NULL);
}

static void short_packets()
{
    WAVEFORMATEX wave = pcm(16, 1, 72000);
    short_queue queue = {};
    queue.stream = open_stream(device, &wave, 1, refill_short, &queue);
    short data[][2] = {{1000}, {2000, 6000}, {-500}, {-1500}, {12345}};
    for (unsigned i = 0; i < 5; ++i)
        queue.packets[i] = (XMEDIAPACKET){data[i], i == 1 ? 4ul : 2ul, NULL, NULL, NULL, NULL};
    queue.stream->Process(&queue.packets[0], NULL);
    DWORD start = frame;
    render("short_refills", 4);
    CHECK(test.short_refill_frames, queue.count == 5 && queue.completed_at[0] == start + 1 &&
          queue.completed_at[1] == start + 2 && queue.completed_at[2] == start + 3 &&
          queue.completed_at[3] == start + 4 && queue.completed_at[4] == start + 4);
    render("starved", 2);
    queue.stream->Process(&queue.packets[1], NULL);
    render("after_starvation", 2);
    queue.stream->Release();
}

/* Tests when a timed flush returns the packet. One release step delays
   the return by 512 frames. The volume stays steady because the amplitude
   envelope is off. A flush without a release returns the packet at the
   next call. */
static void timed_flush()
{
    WAVEFORMATEX wave = pcm(16, 1, 48000);
    LPDIRECTSOUNDSTREAM s = open_stream(device, &wave, 1);
    enum { packet_samples = 600 };
    short data[packet_samples];
    for (unsigned i = 0; i < packet_samples; ++i) data[i] = 4000;
    DWORD done, status;
    XMEDIAPACKET p = {data, sizeof(data), &done, &status, NULL, NULL};
    s->SetVolume(-2000);
    IDirectSoundStream_SetHeadroom(s, 1);
    s->Process(&p, NULL);
    DSENVELOPEDESC envelope = {};
    envelope.dwRelease = 1;
    IDirectSoundStream_SetEG(s, &envelope);
    IDirectSoundStream_FlushEx(s, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
    enum { release_frames = 512, extra_frames = 4 };
    render("flush_deadline", release_frames + extra_frames);
    CHECK(test.flush_boundary, done == release_frames * sizeof(data[0]) && (LONG)status < 0 &&
          status != XMEDIAPACKET_STATUS_PENDING);
    s->Process(&p, NULL);
    IDirectSoundStream_FlushEx(s, 0, DSSTREAMFLUSHEX_ASYNC);
    CHECK(test.zero_flush, stream_status(s) == DSSTREAMSTATUS_READY && !done &&
          (LONG)status < 0 && status != XMEDIAPACKET_STATUS_PENDING);
    s->Release();
}

/* A pause counts from its own frame. The frames before it are rendered first, even fewer than the step that a new
   volume waits for (levels). */
static void pause_at_once()
{
    WAVEFORMATEX wave = pcm(16, 1, 48000);
    LPDIRECTSOUNDSTREAM s = open_stream(device, &wave, 1);
    short data[2 * sound_step_frames];
    for (unsigned i = 0; i < 2 * sound_step_frames; ++i) data[i] = 4000;
    XMEDIAPACKET p = {data, sizeof(data), NULL, NULL, NULL, NULL};
    s->Process(&p, NULL);
    advance("before_pause", sound_step_frames - 1);
    IDirectSoundStream_Pause(s, DSSTREAMPAUSE_PAUSE);
    render("after_pause", 2);
    s->Release();
}

/* The device's own rules for places, without the game's selection of its
   positional processing: the distance, the listener's axes, settings that wait
   for the commit, and a stream that plays into a placed voice. */
static void positions()
{
    WAVEFORMATEX wave = pcm(16, 1, 48000);
    short value = 10000;
    LPDIRECTSOUNDBUFFER b = buffer(&wave, &value, sizeof(value), DSBCAPS_CTRL3D);
    IDirectSound_SetPosition(device, 10, 2, 3, DS3D_IMMEDIATE);
    IDirectSound_SetOrientation(device, 0, 0, 2, 0, 3, 0, DS3D_IMMEDIATE);
    device->SetDistanceFactor(3.048f, DS3D_IMMEDIATE);
    device->SetRolloffFactor(1, DS3D_IMMEDIATE);
    b->SetMinDistance(2, DS3D_IMMEDIATE);
    b->SetMaxDistance(6, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetPosition(b, 10, 2, 3, DS3D_IMMEDIATE);
    b->Play(0, 0, play_looping);
    render("coincident", 2);
    IDirectSoundBuffer_SetPosition(b, 14, 2, 3, DS3D_DEFERRED);
    render("staged_position", 2);
    device->CommitDeferredSettings();
    render("right_distance", 2);
    IDirectSound_SetOrientation(device, 2, 0, 0, 0, 3, 0, DS3D_DEFERRED);
    advance("staged_axes", 2);
    device->CommitDeferredSettings();
    render("rotated_axes", 2);
    IDirectSoundBuffer_SetPosition(b, 10, 2, 15, DS3D_IMMEDIATE);
    render("far_clamp", 2);
    IDirectSoundBuffer_SetPosition(b, 10, 2, 7, DS3D_DEFERRED);
    IDirectSoundBuffer_SetRolloffFactor(b, 2, DS3D_DEFERRED);
    device->CommitDeferredSettings();
    render("source_rolloff", 2);
    IDirectSoundBuffer_SetRolloffFactor(b, 0, DS3D_IMMEDIATE);
    IDirectSound_SetOrientation(device, 0, 0, 2, 0, 3, 0, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetPosition(b, 13, 2, 7, DS3D_IMMEDIATE);
    render("diagonal", 2);
    IDirectSoundBuffer_Release(b);

    DSBUFFERDESC desc = buffer_desc(NULL, 0);
    desc.dwFlags = DSBCAPS_CTRL3D | DSBCAPS_MIXIN;
    device->CreateSoundBuffer(&desc, &b, NULL);
    b->SetMinDistance(1, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetPosition(b, 9, 2, 3, DS3D_IMMEDIATE);
    b->SetVolume(-2000);
    LPDIRECTSOUNDSTREAM s = open_stream(device, &wave, 1);
    s->SetOutputBuffer(b);
    short data[8];
    for (unsigned i = 0; i < 8; ++i) data[i] = 10000;
    XMEDIAPACKET packet = {data, sizeof(data), NULL, NULL, NULL, NULL};
    s->Process(&packet, NULL);
    render("voice_input", 2);
    DSMIXBINVOLUMEPAIR pair[] = {{_mixbin_positional, -2000}, {_mixbin_direct_front_right, -2000}};
    DSMIXBINS bins = {2, pair};
    s->SetMixBins(&bins);
    render("voice_send_and_dry", 2);
    IDirectSoundBuffer_Pause(b, DSBPAUSE_PAUSE);
    render("voice_input_paused", 2);
    s->SetOutputBuffer(NULL);
    render("voice_input_cleared", 2);
    IDirectSoundBuffer_Release(b);
    s->Release();
}

/* Three sounds whose sum is more than 16 bits hold, and then just within. */
static void sum_voices()
{
    WAVEFORMATEX wave = pcm(16, 1, 48000);
    short a[] = {30000, -30000, 30000, -30000}, b[] = {30000, -30000, 30000, -30000};
    short c[] = {0, 0, -30000, 30000};
    LPDIRECTSOUNDBUFFER first = buffer(&wave, a, sizeof(a));
    LPDIRECTSOUNDBUFFER second = buffer(&wave, b, sizeof(b));
    LPDIRECTSOUNDSTREAM s = open_stream(device, &wave, 1);
    XMEDIAPACKET p = {c, sizeof(c), NULL, NULL, NULL, NULL};
    s->Process(&p, NULL);
    first->Play(0, 0, 0);
    second->Play(0, 0, 0);
    render("sum", 4);
    IDirectSoundBuffer_Release(first);
    IDirectSoundBuffer_Release(second);
    s->Release();
}

int main(int argc, char **argv)
{
    test_clock(0);
    device = open_device();
    if (!device) return finish();
    if (argc > 1 && !strcmp(argv[1], "cut")) {
        if (argc > 2) {
            sum_voices();
            render("tail", 257);
        }
        _Exit(failed != 0);
    }
    if (argc > 1) {
        printf("HOST %d %d\n", test_pulse_attempts(), test_sink_open());
        test_at_frame(481);
        DirectSoundDoWork();
        IDirectSound_Release(device);
        CHECK(test.host_closed, !test_sink_open() && !test_device_references());
        return finish();
    }
    printf("OUTPUT %d %d\n", test_pulse_attempts(), test_sink_open());
    formats();
    transport();
    levels();
    folds();
    packets();
    short_packets();
    timed_flush();
    pause_at_once();
    positions();
    sum_voices();
    advance("release", 2);
    IDirectSound_Release(device);
    CHECK(test.final_frame, !test_device_references());
    return finish();
}
