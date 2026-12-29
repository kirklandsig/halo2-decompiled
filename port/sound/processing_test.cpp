/* Exercises the game's voice controls on an exact frame clock for test_reference.py.
   Start at main for the sequence of tests. They cover filters, oscillators,
   envelopes, obstruction, occlusion, room effects, pitch and Doppler shift.
   The game's own functions supply settings through parameters_test.cpp
   and velocity_test.cpp.

   render prints a SPAN line with the name, first frame and length of each
   stretch of sound. test_reference.py computes the expected samples for it.
   Normally render advances the clock and calls the device once per span.
   With any command-line argument it splits each span into uneven steps
   and calls the device after each step. The recording must stay the same. */
#include "checks.h"
#include "sound_mixbins.h"
#include "sound_driver.h"
#include "sound_effects_image.h"

long sound_filter_eq_gain_coefficient(real decibels);
void program_oscillators(LPDIRECTSOUNDSTREAM stream, bool pitch, bool combined, bool extremes);
void program_envelope(LPDIRECTSOUNDSTREAM stream, real attack_seconds, real release_seconds);
void program_voice_room(LPDIRECTSOUNDBUFFER);
void sound_driver_set_reverb(long effect, const s_sound_driver_reverb *room);
void program_velocity(LPDIRECTSOUNDSTREAM, real, real, real);
void program_pitch(LPDIRECTSOUNDSTREAM, long, real);

static LPDIRECTSOUND device;
static DWORD frame;      /* where the test clock is */
static bool split_clock; /* a span in several calls */

static WAVEFORMATEX pcm(unsigned channels)
{
    WORD align = 2 * channels;
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, (WORD)channels, 48000, 48000ul * align, align, 16, 0};
    return wave;
}

static void render(const char *name, unsigned count)
{
    printf("SPAN %s %lu %u\n", name, frame, count);
    static const unsigned steps[] = {1, 17, 29, 64, 5, 101};
    unsigned part = 0;
    while (count) {
        unsigned step = split_clock ? steps[part++ % NUMBEROF(steps)] : count;
        if (step > count) step = count;
        frame += step;
        test_at_frame(frame);
        DirectSoundDoWork();
        count -= step;
    }
}

static LPDIRECTSOUNDBUFFER source(WAVEFORMATEX *wave, short *data, DWORD size)
{
    DSBUFFERDESC desc = buffer_desc(wave, 0);
    LPDIRECTSOUNDBUFFER b = NULL;
    device->CreateSoundBuffer(&desc, &b, NULL);
    IDirectSoundBuffer_SetBufferData(b, data, size);
    return b;
}

static void submit(LPDIRECTSOUNDSTREAM s, short *data, DWORD bytes)
{
    XMEDIAPACKET p = {data, bytes, NULL, NULL, NULL, NULL};
    CHECK(stream.Process, SUCCEEDED(s->Process(&p, NULL)));
}

/* Returns a filter's settings as the device takes them: 1,200 and 6,000 Hz, the gains that
   MODE takes, and 2 for the equalizer's quality, which runs from 0 to 7. With ENDPOINTS the
   quality is 7, and the frequencies and a gain are beyond the ends of what the game's
   writers give. */
static DSFILTERDESC description(DWORD mode, bool endpoints = false)
{
    DSFILTERDESC d = {mode, endpoints ? 7ul : 2ul};
    d.adwCoefficients[0] = sound_filter_frequency_coefficient(endpoints ? 10.f : 1200.f);
    d.adwCoefficients[1] = mode == DSFILTER_MODE_PARAMEQ ? sound_filter_eq_gain_coefficient(7.5f) :
                                sound_filter_gain_coefficient(endpoints ? 36.f : 0.f);
    d.adwCoefficients[2] = sound_filter_frequency_coefficient(endpoints ? 10000.f : 6000.f);
    d.adwCoefficients[3] = mode == DSFILTER_MODE_DLS2 ? sound_filter_gain_coefficient(3.5f) :
                                sound_filter_eq_gain_coefficient(-7.5f);
    return d;
}

/* Each kind of filter over a click on a stream, a filter that is switched off or
   rings on after the last sample, and one that two streams share. */
static void filters()
{
    struct filter_case { DWORD mode; const char *name; bool endpoints; };
    const filter_case cases[] = {
        {DSFILTER_MODE_BYPASS, "bypass", false},
        {DSFILTER_MODE_DLS2, "lowpass", false},
        {DSFILTER_MODE_PARAMEQ, "equalizer", false},
        {DSFILTER_MODE_MULTI, "combined", false},
        {DSFILTER_MODE_DLS2, "filter_limits", true}
    };
    for (const filter_case &test : cases) {
        unsigned channels = test.mode == DSFILTER_MODE_MULTI ? 1 : 2;
        WAVEFORMATEX wave = pcm(channels);
        short data[192] = {};
        data[0] = 12000;
        if (channels == 2)
            data[9] = -8000;
        DSFILTERDESC d = description(test.mode, test.endpoints);
        LPDIRECTSOUNDSTREAM s = open_stream(device, &wave, 1);
        s->SetFilter(&d);
        submit(s, data, 96 * wave.nBlockAlign);
        render(test.name, 96);
        s->Release();
    }

    WAVEFORMATEX wave = pcm(1);
    short data[128] = {12000};
    DSFILTERDESC d = description(DSFILTER_MODE_DLS2);
    LPDIRECTSOUNDBUFFER b = source(&wave, data, sizeof(data));
    IDirectSoundBuffer_SetFilter(b, &d);
    b->Play(0, 0, 0);
    render("buffer_filter", 17);
    d.dwMode = DSFILTER_MODE_BYPASS;
    IDirectSoundBuffer_SetFilter(b, &d);
    render("switch_bypass", 11);
    IDirectSoundBuffer_Release(b);

    b = source(&wave, data, 2);
    d.dwMode = DSFILTER_MODE_DLS2;
    IDirectSoundBuffer_SetFilter(b, &d);
    b->Play(0, 0, 0);
    render("buffer_ring", 127);
    CHECK(test.buffer_ring, !buffer_status(b) && test_cursor(b) == 2);
    IDirectSoundBuffer_Release(b);
    LPDIRECTSOUNDSTREAM one = open_stream(device, &wave, 1);
    one->SetFilter(&d);
    DWORD done = 0, result = 1;
    XMEDIAPACKET packet = {data, 2, &done, &result, NULL, NULL};
    one->Process(&packet, NULL);
    render("stream_ring", 127);
    CHECK(test.stream_ring, done == 2 && result == XMEDIAPACKET_STATUS_SUCCESS);
    one->Release();

    DSBUFFERDESC bus = buffer_desc(NULL, 0);
    bus.dwFlags = DSBCAPS_MIXIN;
    device->CreateSoundBuffer(&bus, &b, NULL);
    d.dwMode = DSFILTER_MODE_DLS2;
    IDirectSoundBuffer_SetFilter(b, &d);
    LPDIRECTSOUNDSTREAM a = open_stream(device, &wave, 1);
    LPDIRECTSOUNDSTREAM c = open_stream(device, &wave, 1);
    a->SetOutputBuffer(b);
    c->SetOutputBuffer(b);
    submit(a, data, 2);
    short second = -3000;
    submit(c, &second, 2);
    render("shared_filter", 1);
    render("shared_filter_tail", 95);
    a->Release();
    c->Release();
    IDirectSoundBuffer_Release(b);
}

/* A triangle wave of 750 Hz. */
static short tone(unsigned index)
{
    int phase = index % 64;
    return (phase < 32 ? phase - 16 : 48 - phase) * 512;
}

/* Test the oscillator that changes pitch and the one that changes filter
   cutoff and volume together. Check pitch across a pause. Test the volume
   envelope through attack and release, including release during attack. */
static void modulation()
{
    enum { combined_oscillator = 0, pitch_oscillator = 1 };
    const bool with_pitch = true, without_pitch = false;
    const bool with_combined = true, without_combined = false;
    const bool extreme_settings = true, usual_settings = false;

    WAVEFORMATEX wave = pcm(1);
    static short data[8192];
    for (unsigned i = 0; i < 8192; ++i)
        data[i] = tone(i);
    LPDIRECTSOUNDSTREAM s = open_stream(device, &wave, 2);
    program_oscillators(s, with_pitch, with_combined, extreme_settings);
    const DSLFODESC *pitch = test_lfo(s, pitch_oscillator);
    const DSLFODESC *combined = test_lfo(s, combined_oscillator);
    CHECK(test.depth_limits, pitch->dwDelay == 65535 && pitch->dwDelta == 1023 && pitch->lPitchModulation == -128 &&
          combined->dwDelta == 1023 && combined->lFilterCutOffRange == -128 && combined->lAmplitudeModulation == 128);
    program_oscillators(s, with_pitch, without_combined, usual_settings);
    CHECK(test.pitch_settings, pitch->dwDelay == 3 && pitch->dwDelta == 512 && pitch->lPitchModulation == 64);
    submit(s, data, 257 * 2);
    submit(s, data + 257, sizeof(data) - 257 * 2);
    render("pitch_on", 2109);
    s->Pause(DSSTREAMPAUSE_PAUSE);
    render("osc_pause", 47);
    s->Pause(DSSTREAMPAUSE_RESUME);
    render("pitch_resume", 2051);
    program_oscillators(s, without_pitch, without_combined, usual_settings);
    render("pitch_reset", 64);
    s->Release();

    s = open_stream(device, &wave, 1);
    program_oscillators(s, with_pitch, with_combined, usual_settings);
    combined = test_lfo(s, combined_oscillator);
    CHECK(test.combined_settings, combined->lFilterCutOffRange == 24 && combined->lAmplitudeModulation == -48);
    submit(s, data, sizeof(data));
    render("combined_oscillators", 4096);
    s->Release();

    s = open_stream(device, &wave, 1);
    program_oscillators(s, without_pitch, with_combined, usual_settings);
    DSFILTERDESC mixed = description(DSFILTER_MODE_MULTI);
    s->SetFilter(&mixed);
    submit(s, data, sizeof(data));
    render("moving_lowpass_fixed_peak", 2048);
    s->Release();

    s = open_stream(device, &wave, 1);
    for (unsigned i = 0; i < 8192; ++i) data[i] = 12000;
    program_envelope(s, .012f, .012f);
    submit(s, data, sizeof(data));
    render("attack", 512);
    render("sustain", 53);
    IDirectSoundStream_FlushEx(s, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
    render("release_gain", 515);
    submit(s, data, sizeof(data));
    render("new_attack", 197);
    IDirectSoundStream_FlushEx(s, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
    render("release_during_attack", 514);
    s->Release();
}

static short alternating[] = {12000, 0};

/* Tests the direct path of a sound. It is open while the new settings wait for the commit,
   then obstructed, then occluded as well, then silent. */
static void environment()
{
    WAVEFORMATEX wave = pcm(1);
    LPDIRECTSOUNDBUFFER b = source(&wave, alternating, sizeof(alternating));
    DSI3DL2BUFFER e = {};
    IDirectSoundBuffer_SetI3DL2Source(b, &e, DS3D_IMMEDIATE);
    b->Play(0, 0, play_looping);
    e.lDirect = -600;
    e.Obstruction.lHFLevel = -2000;
    e.Occlusion.flLFRatio = .25f;
    IDirectSoundBuffer_SetI3DL2Source(b, &e, DS3D_DEFERRED);
    render("open_direct", 64);
    device->CommitDeferredSettings();
    render("obstructed_direct", 97);
    e.Occlusion.lHFLevel = -2400;
    e.lDirectHF = -300;
    IDirectSoundBuffer_SetI3DL2Source(b, &e, DS3D_IMMEDIATE);
    render("occluded_direct", 95);
    e.lDirect = -6400;
    IDirectSoundBuffer_SetI3DL2Source(b, &e, DS3D_IMMEDIATE);
    render("muted_direct", 16);
    IDirectSoundBuffer_Release(b);
}

static void load_image()
{
    DSEFFECTIMAGELOC location = {_image_effect_first_reverb, _image_effect_crosstalk};
    LPDSEFFECTIMAGEDESC image = NULL;
    CHECK(XAudioDownloadEffectsImage, SUCCEEDED(XAudioDownloadEffectsImage("room", &location,
          XAUDIO_DOWNLOADFX_XBESECTION, &image)) && image);
}

static void route_to(LPDIRECTSOUNDBUFFER b, DWORD bin)
{
    DSMIXBINVOLUMEPAIR pair = {bin, 0};
    DSMIXBINS bins = {1, &pair};
    b->SetMixBins(&bins);
}

static LPDIRECTSOUNDBUFFER effect_return(unsigned input, unsigned output)
{
    DSBUFFERDESC desc = buffer_desc(NULL, 0);
    desc.dwFlags = DSBCAPS_FXIN2;
    desc.dwInputMixBin = input;
    LPDIRECTSOUNDBUFFER b = NULL;
    device->CreateSoundBuffer(&desc, &b, NULL);
    route_to(b, output);
    b->Play(0, 0, 0);
    return b;
}

/* A room, a source that plays into it, and the source's own settings: each
   part goes on with what the one before it left. */
struct room_scene {
    LPDIRECTSOUNDBUFFER b;
    DSI3DL2BUFFER e;
    s_sound_driver_reverb room;
};

/* The room's first returns, and the same with something in the sound's way. */
static void early_returns(room_scene *scene)
{
    LPDIRECTSOUNDBUFFER b = scene->b;
    DSI3DL2BUFFER &e = scene->e;
    s_sound_driver_reverb &room = scene->room;
    load_image();
    sound_driver_set_reverb(_image_effect_first_reverb, &room);
    b->Play(0, 0, 0);
    render("early_wet", 96);

    load_image();
    room.reflections_delay = 0;
    room.room_hf = -6;
    sound_driver_set_reverb(_image_effect_first_reverb, &room);
    e.lRoom = -600;
    e.lRoomHF = -200;
    e.Occlusion.lHFLevel = -2000;
    e.Occlusion.flLFRatio = .25f;
    IDirectSoundBuffer_SetI3DL2Source(b, &e, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    b->Play(0, 0, play_looping);
    render("occluded_wet", 127);
    b->StopEx(0, 0);
}

/* Plays the lingering echo of a room with its early reflections turned off.
   The second run increases diffusion, density and decay time and changes
   how quickly high frequencies fade. */
static void late_field(room_scene *scene)
{
    LPDIRECTSOUNDBUFFER b = scene->b;
    DSI3DL2BUFFER &e = scene->e;
    s_sound_driver_reverb &room = scene->room;
    load_image();
    room.room_hf = 0;
    room.reflections = -100;
    room.reverb = 0;
    room.reverb_delay = .002f;
    sound_driver_set_reverb(_image_effect_first_reverb, &room);
    e.lRoom = e.lRoomHF = e.Occlusion.lHFLevel = 0;
    IDirectSoundBuffer_SetI3DL2Source(b, &e, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    b->Play(0, 0, 0);
    render("late_tail", 24576);

    load_image();
    room.diffusion = .8f;
    room.density = .4f;
    room.decay_time = .6f;
    room.decay_hf_ratio = .5f;
    sound_driver_set_reverb(_image_effect_first_reverb, &room);
    b->Play(0, 0, 0);
    render("diffuse_tail", 24000);
}

/* A room at its lowest level is off, and one that comes back, or whose image
   is loaded again, has nothing left of its old sound. */
static void room_off_and_on(room_scene *scene)
{
    LPDIRECTSOUNDBUFFER b = scene->b;
    s_sound_driver_reverb &room = scene->room;
    room.room = -100;
    sound_driver_set_reverb(_image_effect_first_reverb, &room);
    CHECK(test.room_floor, test_effect(_image_effect_first_reverb)->I3DL2Reverb.lRoom == -6400);
    b->Play(0, 0, play_looping);
    render("room_floor", 5000);
    b->StopEx(0, 0);
    room.room = 0;
    sound_driver_set_reverb(_image_effect_first_reverb, &room);
    render("cleared_tail", 2300);
    b->Play(0, 0, 0);
    render("before_reload", 192);
    load_image();
    sound_driver_set_reverb(_image_effect_first_reverb, &room);
    render("reloaded_tail", 2300);
}

/* Two rooms, each with its return to one side, then one return stopped. */
static void two_rooms(room_scene *scene)
{
    LPDIRECTSOUNDBUFFER b = scene->b;
    DSI3DL2BUFFER &e = scene->e;
    s_sound_driver_reverb &room = scene->room;
    load_image();
    room.diffusion = room.density = room.reverb_delay = 0;
    room.reflections = 0;
    room.reverb = -100;
    room.reflections_delay = .001f;
    sound_driver_set_reverb(_image_effect_first_reverb, &room);
    room.reflections_delay = .002f;
    sound_driver_set_reverb(_image_effect_second_reverb, &room);
    enum { second_room_front_right = _mixbin_first_reverb_output + 5 };
    LPDIRECTSOUNDBUFFER send = effect_return(_mixbin_reverb_send, _mixbin_reverb);
    LPDIRECTSOUNDBUFFER left = effect_return(_mixbin_first_reverb_output, _mixbin_front_left);
    LPDIRECTSOUNDBUFFER right = effect_return(second_room_front_right, _mixbin_front_right);
    left->SetVolume(-600);
    right->SetVolume(-2000);
    route_to(b, _mixbin_reverb_send);
    e.lDirect = 0;
    IDirectSoundBuffer_SetI3DL2Source(b, &e, DS3D_IMMEDIATE);
    e.lDirect = -6400;
    IDirectSoundBuffer_SetI3DL2Source(send, &e, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    b->Play(0, 0, 0);
    render("two_returns", 128);
    left->StopEx(0, 0);
    b->Play(0, 0, 0);
    render("stopped_return", 128);
    IDirectSoundBuffer_Release(right);
    IDirectSoundBuffer_Release(left);
    IDirectSoundBuffer_Release(send);
}

/* The room's part of a sound three units away. */
static void room_distance(room_scene *scene)
{
    WAVEFORMATEX wave = pcm(1);
    LPDIRECTSOUNDBUFFER b;
    DSI3DL2BUFFER &e = scene->e;
    s_sound_driver_reverb &room = scene->room;
    load_image();
    room.reflections_delay = 0;
    room.room_rolloff = 1;
    sound_driver_set_reverb(_image_effect_first_reverb, &room);
    DSBUFFERDESC desc = buffer_desc(&wave, 0);
    desc.dwFlags = DSBCAPS_CTRL3D;
    device->CreateSoundBuffer(&desc, &b, NULL);
    IDirectSoundBuffer_SetBufferData(b, alternating, sizeof(alternating));
    b->SetMinDistance(1, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetPosition(b, 0, 0, 3, DS3D_IMMEDIATE);
    route_to(b, _mixbin_reverb);
    e.flRoomRolloffFactor = .5f;
    IDirectSoundBuffer_SetI3DL2Source(b, &e, DS3D_IMMEDIATE);
    b->Play(0, 0, 0);
    render("room_distance", 2);
    IDirectSoundBuffer_Release(b);
}

static void reverb()
{
    WAVEFORMATEX wave = pcm(1);
    room_scene scene = {source(&wave, alternating, sizeof(alternating))};
    route_to(scene.b, _mixbin_reverb);
    scene.e.lDirect = -6400;
    scene.e.Obstruction.lHFLevel = -6400;
    IDirectSoundBuffer_SetI3DL2Source(scene.b, &scene.e, DS3D_IMMEDIATE);
    scene.room.decay_time = .2f;
    scene.room.decay_hf_ratio = 1;
    scene.room.reverb = -100;
    scene.room.reflections_delay = .001f;
    scene.room.hf_reference = 5000;
    early_returns(&scene);
    late_field(&scene);
    room_off_and_on(&scene);
    two_rooms(&scene);
    IDirectSoundBuffer_Release(scene.b);
    room_distance(&scene);
}

/* Returns true if ACTUAL differs from EXPECTED by no more than TOLERANCE. */
static constexpr bool rate_in_range(DWORD actual, DWORD expected, DWORD tolerance)
{
    return actual >= expected - tolerance && actual <= expected + tolerance;
}

static_assert(rate_in_range(99, 100, 1) && rate_in_range(101, 100, 1) &&
              !rate_in_range(98, 100, 1) && !rate_in_range(102, 100, 1), "rate tolerance includes both endpoints");

/* A sound the game leaves at its own pitch plays at its own rate, whichever of the three it has. */
static void game_rates()
{
    static const DWORD rates[] = {22050, 44100, 32000};
    for (long format = 0; format < NUMBEROF(rates); ++format) {
        WAVEFORMATEX wave = pcm(1);
        wave.nSamplesPerSec = rates[format];
        wave.nAvgBytesPerSec = rates[format] * 2;
        LPDIRECTSOUNDSTREAM s = open_stream(device, &wave, 1);
        DWORD own = rates[format] * 4096, tolerance = own / 10000;
        CHECK(test.own_rate, test_rate(s) == own);
        program_pitch(s, format, 0);
        CHECK(test.asked_rate, rate_in_range(test_rate(s), own, tolerance));
        program_pitch(s, format, 1200);
        CHECK(test.game_octave, rate_in_range(test_rate(s), 2 * own, 2 * tolerance));
        s->Release();
    }
}

/* The game's own Doppler shift, by the speeds of the source and the listener. */
static void velocities()
{
    WAVEFORMATEX wave = pcm(1);
    short data[2048];
    for (unsigned i = 0; i < 2048; ++i)
        data[i] = tone(i);
    struct motion { const char *name; float source, listener, scale; };
    const motion cases[] = {
        {"stationary", 0, 0, 1}, {"approaching", -32, 10, 1}, {"receding", 65, -8, .5f},
        {"zero_scale", 65, -8, 0}, {"upper_doppler", -200, 0, 1}, {"lower_doppler", 100, -110, 1}
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        LPDIRECTSOUNDSTREAM s = open_stream(device, &wave, 1);
        program_velocity(s, cases[i].source, cases[i].listener, cases[i].scale);
        submit(s, data, sizeof(data));
        render(cases[i].name, 257);
        s->Release();
    }
}

/* Sends a buffer to the left speaker and to the room. */
static void route_to_left_and_room(LPDIRECTSOUNDBUFFER b)
{
    DSMIXBINVOLUMEPAIR pair[] = {{_mixbin_direct_front_left, 0}, {_mixbin_reverb, 0}};
    DSMIXBINS bins = {2, pair};
    b->SetMixBins(&bins);
}

/* Makes a room, and a voice in it with the settings that the game's own driver works out. */
static LPDIRECTSOUNDBUFFER voice_in_a_room()
{
    load_image();
    s_sound_driver_reverb room = {};
    room.reverb = -100;
    room.hf_reference = 5000;
    sound_driver_set_reverb(_image_effect_first_reverb, &room);
    DSBUFFERDESC desc = buffer_desc(NULL, 0);
    desc.dwFlags = DSBCAPS_CTRL3D | DSBCAPS_MIXIN;
    LPDIRECTSOUNDBUFFER b = NULL;
    device->CreateSoundBuffer(&desc, &b, NULL);
    program_voice_room(b);
    device->CommitDeferredSettings();
    return b;
}

/* The room settings of a voice as the game's own driver works them out. */
static void game_environment()
{
    LPDIRECTSOUNDBUFFER b = voice_in_a_room();
    route_to_left_and_room(b);
    const DSI3DL2BUFFER &e = test_source(b)->environment;
    CHECK(test.game_environment, e.lDirect == -602 && e.lDirectHF == -249 && e.lRoom == -1804 &&
          e.lRoomHF == e.lRoom && e.Obstruction.lHFLevel == -1204 && e.Occlusion.lHFLevel == -602);
    WAVEFORMATEX wave = pcm(1);
    LPDIRECTSOUNDSTREAM s = open_stream(device, &wave, 1);
    s->SetOutputBuffer(b);
    short impulse = 12000;
    submit(s, &impulse, 2);
    render("game_environment", 192);
    s->Release();
    IDirectSoundBuffer_Release(b);
}

/* Plays through an input with a filter of its own, as the game's left and right sends have it. The voice
   brings one sound for the speakers and another for the room. Once it is gone, a stream brings one sound
   for both, while the filter still rings differently for each. */
static void filtered_send()
{
    const DWORD input = _mixbin_reverb_send;
    LPDIRECTSOUNDBUFFER b = voice_in_a_room(), send = effect_return(input, _mixbin_direct_front_left);
    route_to_left_and_room(send);
    route_to(b, input);
    DSFILTERDESC d = description(DSFILTER_MODE_DLS2);
    IDirectSoundBuffer_SetFilter(send, &d);
    WAVEFORMATEX wave = pcm(1);
    LPDIRECTSOUNDSTREAM apart = open_stream(device, &wave, 1), same = open_stream(device, &wave, 1);
    apart->SetOutputBuffer(b);
    DSMIXBINVOLUMEPAIR pair = {input, 0};
    DSMIXBINS bins = {1, &pair};
    same->SetMixBins(&bins);
    short first = 12000, second = -8000;
    submit(apart, &first, 2);
    render("filtered_send", 96);
    apart->Release();
    IDirectSoundBuffer_Release(b);
    submit(same, &second, 2);
    render("filtered_send_after", 96);
    same->Release();
    IDirectSoundBuffer_Release(send);
}

int main(int argc, char **)
{
    split_clock = argc > 1;
    test_clock(0);
    device = open_device();
    if (!device) return finish();
    printf("OUTPUT %d %d\n", test_pulse_attempts(), test_sink_open());
    filters();
    modulation();
    environment();
    reverb();
    game_rates();
    velocities();
    game_environment();
    filtered_send();
    IDirectSound_Release(device);
    return finish();
}
