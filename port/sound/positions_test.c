/* Tests placed sounds, how much sound reaches the rooms and how the gains
   change as a sound moves or begins in the voice of another. These are
   test.py's "positions", "room sends", "gliding gains" and "a voice taken
   over" tests. test_positions.py checks the level in each of ten bands
   for "noise" and "both", the onset of the second sound for "inherited"
   and the level and largest step for "pass". Elsewhere it works out each
   sample, skipping the first three sounds and their reflections in "lost".

   Start at run to see how each test sets up the device. play_at plays
   one sound at a fixed position. play_moving moves the sound or turns
   the listener at regular intervals. play_pacing varies the intervals.
   play_inherited plays two streams into one voice.

     positions_test light|plain ahead|turned [MODE]

   "light" selects the game's four-channel positional processing, "plain"
   leaves it out. The listener faces +Z ("ahead") or +X ("turned"), with +Y up.
   The device is on the test clock, with the output and the channels that the
   environment names. Placed voices use the bins the game gives its 3D buffers.
   "noise", "both" and "pass" also play a plain voice at full level. Distance does
   not reduce the level except in the test with an infinite maximum distance
   and one click in "ears".

   With no MODE a sound of 0.1 s plays at each of the positions below in turn,
   with 0.1 s of silence after it. MODE is one of these:

     ears        clicks at each angle step, then at different heights and distances.
     pass        a steady sound gains a place, crosses ahead, turns back and loses its place.
     noise       ten bands of noise without a place and at each angle step.
     both        the same with a second copy playing straight to the speakers.
     walk:STEPS  a block per move ahead or behind, a quarter block to either side.
     endings     sounds of 200 to 300 frames on each side of the listener.
     stop_input  a stream keeps feeding a voice as it stops and moves straight ahead.
     flush       the stream is flushed and refilled just as a packet ends.
     refill      the next packet continues the same sound without a flush.
     room        the same with the first room on and 0.2 s between sounds. The room
                 returns its early reflections together 0.15 s after its input and
                 nothing else, so what its bin took is heard by itself.
     lost        the same after three sounds that each have an infinity: in
                 the place, in the farthest distance, and in the room's loss
                 with no distance. They must leave the others as they are.
     moving      one voice goes through the positions while it plays, a new
                 one every second work call (40 ms).
     turning     one voice stays, and the listener faces another way every
                 fourth work call.
     restarting  one voice is given its sound again at a new place every
                 fourth work call, while it plays.
     stopping    the same, but the voice is stopped, moved, and played on from
                 where it was. A sound that starts has its own gains from its
                 first frame, with no glide from the last sound's.
     pacing      one voice moves at an uneven pace (the table below).
     inherited   two streams play into one voice, one after the other, as the
                 game gives a new sound the voice of one that has ended. The
                 first is at the right behind a wall, where its voice still
                 dies away as the second begins at the left.

   It prints SPEAKERS (the device's answer for its speakers), TAIL (whether
   the buffer is playing and whether its tail remains), ROOM (the effect
   and the delay in frames), POSITION (its number and place), START (the
   frame at which the second sound of "inherited" begins), MOVING (the first
   20 work calls and the frames of each), PACING (the number of entries in
   pace, their total milliseconds and the moves) and DONE. It builds for Linux. */
#include "placed_voice_test.h"
#include "routing.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundDoWork, 0);
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
ENTRY(IDirectSound_GetSpeakerConfig, 8);
ENTRY(IDirectSound_SetPosition, 20);
ENTRY(IDirectSound_SetDistanceFactor, 12);
ENTRY(IDirectSound_SetOrientation, 32);
ENTRY(IDirectSound_CommitDeferredSettings, 4);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_SetPosition, 20);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_SetVolume, 8);
ENTRY(IDirectSoundBuffer_StopEx, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSoundBuffer_SetI3DL2Source, 12);
ENTRY(IDirectSound_CreateSoundStream, 16);
ENTRY(IDirectSoundStream_SetHeadroom, 8);
ENTRY(IDirectSoundStream_SetOutputBuffer, 8);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, frames = rate / 10, gap_ms = 100, room_gap_ms = 200, step_ms = 20,
       move_steps = 20, move_hold = 2, turn_hold = 4,
       step_frames = rate / 1000 * step_ms, after_steps = 5 };

/* Every sound here: whole samples of 16 bits, one channel. */
static WAVEFORMATEX mono = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};

/* The positions, the listener at the origin: ahead, to each side, behind,
   between, above, below and coincident. */
static const float positions[][3] = {
    {0, 0, 2}, {-3, 0, 0}, {3, 0, 0}, {0, 0, -1}, {-1, 0, 1}, {1.5f, 0, -0.5f},
    {0, 2, 0}, {1, -1, 2}, {-2, 0.5f, -3}, {0, 0, 0},
};
enum { position_count = sizeof(positions) / sizeof(positions[0]) };

/* Sets the duration of each work call in milliseconds on the test clock
   and says whether the voice moves to the next position before the call.
   REST holds the position for 20 ms.
   A glide normally lasts as long as the interval between moves. After
   the voice stays still for several game frames, the glide uses the
   length of the last game frame instead. The table tests both rules,
   the minimum of 256 frames and the maximum of half a second. It also
   starts a new move before the previous glide finishes. */
#define REST {20, 0}
static const struct { unsigned short ms, move; } pace[] = {
    REST, REST,                                     /* placed: 40 ms at the first position */
    {20, 1}, REST,                                  /* a move 40 ms after the start, 40 ms to the next */
    {20, 1},                                        /* 40 ms after the last, the next one 20 ms on */
    {20, 1}, REST, REST,                            /* 20 ms after the last, then 60 ms at rest */
    {5, 1},                                         /* 60 ms after the last, the next one 5 ms on */
    {5, 1},                                         /* 5 ms after the last: under a block */
    {20, 1}, REST, REST, REST, REST, REST, REST, REST,  /* 5 ms after the last; then 160 ms at rest */
    {20, 1}, REST, REST, REST,                      /* 160 ms after the last: the game's pace, 20 ms */
    {20, 1}, REST, REST, REST,                      /* 80 ms after the last: the same; then 600 ms at rest: */
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    {20, 1}, REST,                                  /* the same */
    {5, 0},                                         /* 550 ms at rest, the last frame of the game 5 ms: */
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, {5, 0},
    {20, 1},                                        /* the game's pace, under a block */
    {600, 0},                                       /* one frame of the game of 600 ms */
    {20, 1}, REST, REST, REST, REST,                /* the game's pace, over half a second: 500 ms to arrive */
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    {5, 0},                                         /* 505 ms at rest, the last frame of the game 5 ms: */
    {1, 1}, REST, REST,                             /* a block, though the block after the move is 48 frames */
};
enum { pace_steps = sizeof(pace) / sizeof(pace[0]), pace_ms = 2726 };

static int16_t sound[frames], long_sound[move_steps * step_frames], pace_sound[pace_ms * (rate / 1000)];

/* The listener's facings for "turning", +Y up: ahead, to each side,
   behind and between. */
static const float facings[][3] = {{0, 0, 1}, {1, 0, 0}, {0, 0, -1}, {-1, 0, 0}, {0.6f, 0, 0.8f}};

/* Place the voice immediately. Only the pacing test defers moves until the next commit. */
static void place_voice(LPDIRECTSOUNDBUFFER voice, const float at[3])
{
    IDirectSoundBuffer_SetPosition(voice, at[0], at[1], at[2], DS3D_IMMEDIATE);
}

/* Advances the test clock and runs the device through one short sound and the gap after it. */
static void advance_sound_and_gap(unsigned silence_ms)
{
    for (unsigned spent = 0; spent < 1000 * frames / rate + silence_ms; spent += step_ms) {
        test_advance(step_ms);
        DirectSoundDoWork();
    }
}

/* Plays the short sound once at the position AT and waits GAP milliseconds
   afterwards. FARTHEST is the voice's maximum distance. Returns 1, or
   0 if the buffer cannot be created. */
static int play_at(const float *at, unsigned gap, float farthest)
{
    LPDIRECTSOUNDBUFFER b = test_create_placed_voice(&mono, farthest);
    if (!b)
        return 0;
    place_voice(b, at);
    IDirectSoundBuffer_SetBufferData(b, sound, sizeof(sound));
    IDirectSoundBuffer_Play(b, 0, 0, 0);
    advance_sound_and_gap(gap);
    IDirectSoundBuffer_Release(b);
    return 1;
}

enum play_mode { ear_clicks, band_noise, both_paths, pass_by, walk, endings, stop_input, flush_stream, refill, fixed_source,
                 room_echo, lost_sources, moving_source, turning_listener, restarting_sound, stopping_sound,
                 pacing_source, inherited_voice, invalid_mode };

/* An omitted mode plays at each fixed position. Reject any unknown name. */
static enum play_mode parse_mode(const char *name)
{
    if (!name) return fixed_source;
    if (!strncmp(name, "walk:", 5)) return walk;
    if (!strcmp(name, "pass")) return pass_by;
    if (!strcmp(name, "noise")) return band_noise;
    if (!strcmp(name, "both")) return both_paths;
    if (!strcmp(name, "ears")) return ear_clicks;
    if (!strcmp(name, "endings")) return endings;
    if (!strcmp(name, "stop_input")) return stop_input;
    if (!strcmp(name, "flush")) return flush_stream;
    if (!strcmp(name, "refill")) return refill;
    if (!strcmp(name, "room")) return room_echo;
    if (!strcmp(name, "lost")) return lost_sources;
    if (!strcmp(name, "moving")) return moving_source;
    if (!strcmp(name, "turning")) return turning_listener;
    if (!strcmp(name, "restarting")) return restarting_sound;
    if (!strcmp(name, "stopping")) return stopping_sound;
    if (!strcmp(name, "pacing")) return pacing_source;
    if (!strcmp(name, "inherited")) return inherited_voice;
    return invalid_mode;
}

/* Plays one voice through one of four modes: KIND moves the source, turns
   the listener, restarts the sound or stops and resumes it. Returns 1 after
   the run, or 0 if the buffer cannot be created.
   In "turning" the voice stays at (1, 0, 2).
   The other modes start playback at positions[0].
   Moves occur between work calls, so a glide begins with the next work
   call's first block of 256 frames. */
static int play_moving(LPDIRECTSOUND device, enum play_mode kind)
{
    LPDIRECTSOUNDBUFFER b = test_create_placed_voice(&mono, FLT_MAX);
    if (!b)
        return 0;
    IDirectSoundBuffer_SetPosition(b, 1, 0, 2, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetBufferData(b, long_sound, sizeof(long_sound));
    for (unsigned step = 0; step < move_steps + after_steps; ++step) {
        if (step < move_steps) {
            switch (kind) {
            case turning_listener: {
                const float *facing = facings[step / turn_hold];
                IDirectSound_SetOrientation(device, facing[0], facing[1], facing[2], 0, 1, 0, DS3D_IMMEDIATE);
                break;
            }
            case moving_source:
                place_voice(b, positions[step / move_hold]);
                break;
            case restarting_sound:
            case stopping_sound:
                if (step % turn_hold)
                    break;
                if (kind == stopping_sound)
                    IDirectSoundBuffer_StopEx(b, 0, 0);
                else
                    IDirectSoundBuffer_SetBufferData(b, long_sound, sizeof(long_sound));
                place_voice(b, positions[step / turn_hold]);
                IDirectSoundBuffer_Play(b, 0, 0, 0);
                break;
            default:
                break;
            }
        }
        if (!step)
            IDirectSoundBuffer_Play(b, 0, 0, 0);
        test_advance(step_ms);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

/* Plays one voice through the positions repeatedly at the intervals in pace.
   Returns 1 after the run or 0 if the intervals do not add up to pace_ms
   or the buffer cannot be created.
   Playback begins 0.1 s after the device starts so the device's frame number
   differs from the voice's age. As in the game, each move is deferred.
   The test commits the settings before each work call in the loop.
   The game calls DirectSoundDoWork at the start of a frame and commits
   the settings at the end. */
static int play_pacing(LPDIRECTSOUND device)
{
    unsigned at = 0, total = 0, moves = 0;
    for (unsigned step = 0; step < pace_steps; ++step) {
        total += pace[step].ms;
        moves += pace[step].move;
    }
    printf("PACING %d %u %u\n", pace_steps, total, moves);
    if (total != pace_ms)
        return 0;
    LPDIRECTSOUNDBUFFER b = test_create_placed_voice(&mono, FLT_MAX);
    if (!b)
        return 0;
    place_voice(b, positions[0]);
    IDirectSoundBuffer_SetBufferData(b, pace_sound, sizeof(pace_sound));
    test_advance(gap_ms);
    DirectSoundDoWork();
    for (unsigned step = 0; step < pace_steps + after_steps; ++step) {
        if (step < pace_steps && pace[step].move) {
            const float *to = positions[++at % position_count];
            IDirectSoundBuffer_SetPosition(b, to[0], to[1], to[2], DS3D_DEFERRED);
        }
        IDirectSound_CommitDeferredSettings(device);
        if (!step)
            IDirectSoundBuffer_Play(b, 0, 0, 0);
        test_advance(step < pace_steps ? pace[step].ms : step_ms);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

/* Plays two streams in succession through the same voice, first at +X
   and then at -X. Both sounds have one steady value so their low
   frequencies pass through the wall. Returns 1 on success or 0 if the voice
   or a stream cannot be created or a packet cannot be submitted. */
static int play_inherited(LPDIRECTSOUND device)
{
    static const DSI3DL2BUFFER behind_a_wall = {.Occlusion = {.lHFLevel = sound_silent}};
    static const float places[2][3] = {{3, 0, 0}, {-3, 0, 0}};
    static int16_t steady[frames];
    static DWORD bytes[2], status[2];
    enum { silent_ms = 40 };
    LPDIRECTSOUNDBUFFER voice = test_create_placed_voice(NULL, FLT_MAX);
    LPDIRECTSOUNDSTREAM streams[2] = {NULL, NULL};
    if (!voice)
        return 0;
    voice->flags |= DSBCAPS_MIXIN;
    IDirectSoundBuffer_SetI3DL2Source(voice, &behind_a_wall, DS3D_IMMEDIATE);
    for (unsigned i = 0; i < frames; ++i)
        steady[i] = 8000;
    for (unsigned i = 0; i < 2; ++i) {
        DSSTREAMDESC desc = {.dwMaxAttachedPackets = 2, .lpwfxFormat = &mono};
        XMEDIAPACKET packet = {steady, sizeof(steady), &bytes[i], &status[i], NULL, NULL};
        if (IDirectSound_CreateSoundStream(device, &desc, &streams[i], NULL) != S_OK || !streams[i])
            return 0;
        IDirectSoundStream_SetOutputBuffer(streams[i], voice);
        place_voice(voice, places[i]);
        if (i)
            printf("START %lu\n", (unsigned long)test_mix_frame());
        if (test_stream_calls(streams[i])->submit(streams[i], &packet, NULL) != S_OK)
            return 0;
        advance_sound_and_gap(silent_ms);
    }
    for (unsigned i = 0; i < 2; ++i)
        test_stream_calls(streams[i])->release(streams[i]);
    IDirectSoundBuffer_Release(voice);
    return 1;
}

/* Play each length for two blocks, including the silence after the sound.
   Also ask the buffer itself about a sound that ends exactly at the block
   boundary, before the device has a chance to extend it. */
static int play_endings(void)
{
    LPDIRECTSOUNDBUFFER b = test_create_placed_voice(&mono, FLT_MAX);
    if (!b)
        return 0;
    for (unsigned side = 1; side <= 2; ++side) {
        place_voice(b, positions[side]);
        for (unsigned length = 200; length <= 300; ++length) {
            IDirectSoundBuffer_SetBufferData(b, sound, length * sizeof(*sound));
            IDirectSoundBuffer_Play(b, 0, 0, 0);
            test_at_frame(test_mix_frame() + 2 * sound_block_frames);
            DirectSoundDoWork();
        }
    }
    struct sound_pair middle[sound_block_frames] = {0}, rear[sound_block_frames] = {0};
    struct sound_mix mix = {.frames = sound_block_frames};
    if (sound_output_channels() == 6) {
        mix.center_low = middle;
        mix.rear = rear;
    }
    IDirectSoundBuffer_SetBufferData(b, sound, mix.frames * sizeof(*sound));
    IDirectSoundBuffer_Play(b, 0, 0, 0);
    sound_buffer_mix(b, &mix, mix.frames);
    printf("TAIL %d %d\n", b->playing, b->source_tail);
    IDirectSoundBuffer_Release(b);
    return 1;
}

/* Stop the buffer halfway through a packet, or flush the stream at a
   packet boundary. Move the voice from the right to straight ahead at
   that frame. With an ordinary refill it stays at the right. */
static int play_stream(LPDIRECTSOUND device, enum play_mode mode)
{
    LPDIRECTSOUNDBUFFER b = test_create_placed_voice(NULL, FLT_MAX);
    LPDIRECTSOUNDSTREAM s = NULL;
    DSSTREAMDESC desc = {.dwMaxAttachedPackets = 1, .lpwfxFormat = &mono};
    DWORD bytes = sound_block_frames * sizeof(*sound);
    XMEDIAPACKET packet = {.pvBuffer = sound, .dwMaxSize = mode == stop_input ? 2 * bytes : bytes};
    if (!b || IDirectSound_CreateSoundStream(device, &desc, &s, NULL) != S_OK)
        return 0;
    b->flags |= DSBCAPS_MIXIN;
    IDirectSoundStream_SetHeadroom(s, 0);
    IDirectSoundStream_SetOutputBuffer(s, b);
    place_voice(b, positions[2]);
    if (test_stream_calls(s)->submit(s, &packet, NULL) != S_OK)
        return 0;
    test_at_frame(sound_block_frames);
    if (mode == stop_input) {
        IDirectSoundBuffer_StopEx(b, 0, 0);
    } else {
        if (mode == flush_stream)
            test_stream_calls(s)->flush(s);
        packet.pvBuffer = sound + sound_block_frames;
        if (test_stream_calls(s)->submit(s, &packet, NULL) != S_OK)
            return 0;
    }
    if (mode != refill)
        place_voice(b, positions[0]);
    test_at_frame(3 * sound_block_frames);
    DirectSoundDoWork();
    test_stream_calls(s)->release(s);
    IDirectSoundBuffer_Release(b);
    return 1;
}

/* One sample, then silence. End the first block with the sample so a
   delayed ear must still play after the source has finished. */
static int click(float x, float y, float z, float farthest)
{
    static int16_t impulse = 16000;
    LPDIRECTSOUNDBUFFER b = test_create_placed_voice(&mono, farthest);
    if (!b)
        return 0;
    IDirectSoundBuffer_SetPosition(b, x, y, z, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetBufferData(b, &impulse, sizeof(impulse));
    IDirectSoundBuffer_Play(b, 0, 0, 0);
    test_at_frame(test_mix_frame() + 1);
    DirectSoundDoWork();
    test_at_frame(test_mix_frame() + 63);
    DirectSoundDoWork();
    IDirectSoundBuffer_Release(b);
    return 1;
}

static int play_clicks(LPDIRECTSOUND device)
{
    for (int degrees = 0; degrees <= 180; degrees += 3) {
        double radians = degrees * (3.141592653589793 / 180);
        if (!click(sin(radians), 0, cos(radians), FLT_MAX))
            return 0;
    }
    /* Height and handedness, then the half-meter blend, full distance
       and the first boundary between angle steps (1.5 degrees). */
    if (!click(1, 1, 0, FLT_MAX) || !click(-1, 0, 0, FLT_MAX) ||
        !click(0, 0, 0.5f, FLT_MAX) || !click(0, 0, 0.25f, FLT_MAX) ||
        !click(0, 0, 0, FLT_MAX) || !click(3, 4, 0, 9) ||
        !click(0.024f, 0, 1, FLT_MAX) || !click(0.028f, 0, 1, FLT_MAX))
        return 0;
    /* In the game's world units repeat the quarter-meter click, then
       try directly below and just inside half a meter behind. */
    IDirectSound_SetDistanceFactor(device, 3.048f, DS3D_IMMEDIATE);
    return click(0, 0, 0.25f / 3.048f, FLT_MAX) && click(0, -1, 0, FLT_MAX) &&
           click(0, 0, -0.49f / 3.048f, FLT_MAX) && click(0, 1, -0.49f / 3.048f, FLT_MAX);
}

/* Repeat one period of noise in each band. Equal amplitudes and random
   phases spread the power evenly within a band. The first period
   fills the delay and filter history, the second is measured. */
static int play_noise(int both)
{
    enum { period = rate / 50, bands = 10 };
    static const unsigned edge[] = {40, 125, 250, 500, 1000, 2000, 4000, 8000, 12000, 16000, 20000};
    static int16_t noise[bands][2 * period];
    uint32_t seed = 12345;
    for (unsigned band = 0; band < bands; ++band) {
        double values[period] = {0};
        unsigned tones = 0;
        for (unsigned hz = (edge[band] / 50 + 1) * 50; hz < edge[band + 1]; hz += 50) {
            ++tones;
            seed = seed * 1103515245u + 12345u;
            double phase = seed / 4294967296.0;
            for (unsigned i = 0; i < period; ++i)
                values[i] += sin(2 * 3.141592653589793 * (phase + (double)hz * i / rate));
        }
        double scale = 1200 / sqrt(tones / 2.0);
        for (unsigned i = 0; i < period; ++i)
            noise[band][i] = noise[band][i + period] = (int16_t)lrint(scale * values[i]);
    }

    /* The reference voice has no position and feeds both front speakers. */
    DSBUFFERDESC desc = {sizeof(desc), 0, 0, &mono, NULL, 0};
    LPDIRECTSOUNDBUFFER plain = NULL;
    DirectSoundCreateBuffer(&desc, &plain);
    if (!plain)
        return 0;
    IDirectSoundBuffer_SetHeadroom(plain, 0);
    IDirectSoundBuffer_SetBufferData(plain, noise, sizeof(noise));
    for (int degrees = -3; degrees <= 180; degrees += 3) {
        LPDIRECTSOUNDBUFFER placed = NULL;
        if (degrees < 0 || both)
            IDirectSoundBuffer_Play(plain, 0, 0, 0);
        if (degrees >= 0) {
            placed = test_create_placed_voice(&mono, FLT_MAX);
            if (!placed)
                return 0;
            double angle = degrees * (3.141592653589793 / 180);
            IDirectSoundBuffer_SetPosition(placed, sin(angle), 0, cos(angle), DS3D_IMMEDIATE);
            IDirectSoundBuffer_SetBufferData(placed, noise, sizeof(noise));
            IDirectSoundBuffer_Play(placed, 0, 0, 0);
        }
        for (unsigned i = 0; i < 2 * bands; ++i) {
            test_at_frame(test_mix_frame() + period);
            DirectSoundDoWork();
        }
        if (placed)
            IDirectSoundBuffer_Release(placed);
    }
    IDirectSoundBuffer_Release(plain);
    return 1;
}

/* A buffer keeps its 3D flag for life. Hand the same steady signal
   from a plain voice to one straight ahead using their volume glides.
   Then move through center, reversing before the last move is over. */
static int play_pass(LPDIRECTSOUND device)
{
    DSBUFFERDESC desc = {sizeof(desc), 0, 0, &mono, NULL, 0};
    LPDIRECTSOUNDBUFFER plain = NULL, placed = test_create_placed_voice(&mono, FLT_MAX);
    DirectSoundCreateBuffer(&desc, &plain);
    if (!plain || !placed)
        return 0;
    static int16_t level = 8000;
    IDirectSoundBuffer_SetHeadroom(plain, 0);
    IDirectSoundBuffer_SetBufferData(plain, &level, sizeof(level));
    IDirectSoundBuffer_SetBufferData(placed, &level, sizeof(level));
    place_voice(placed, positions[0]);
    IDirectSoundBuffer_SetVolume(placed, -6000);
    IDirectSoundBuffer_Play(plain, 0, 0, play_looping);
    IDirectSoundBuffer_Play(placed, 0, 0, play_looping);
    test_at_frame(sound_block_frames);
    IDirectSound_CommitDeferredSettings(device); /* one block for a voice returning after a long rest */
    IDirectSoundBuffer_SetVolume(plain, sound_silent);
    IDirectSoundBuffer_SetVolume(placed, 0);
    test_at_frame(2 * sound_block_frames);
    DirectSoundDoWork();
    static const unsigned moves[] = {1, 0, 2, 1, 0};
    for (unsigned i = 0; i < sizeof(moves) / sizeof(moves[0]); ++i) {
        place_voice(placed, positions[moves[i]]);
        test_at_frame(test_mix_frame() + (i == 3 ? 64 : sound_block_frames));
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_SetVolume(plain, 0);
    IDirectSoundBuffer_SetVolume(placed, sound_silent);
    test_at_frame(test_mix_frame() + sound_block_frames);
    DirectSoundDoWork();
    IDirectSoundBuffer_Release(plain);
    IDirectSoundBuffer_Release(placed);
    return 1;
}

/* A steady input exposes the gains ahead and behind. Short steps to
   either side let the next move interrupt the glide of the ear filters. */
static int play_walk(const char *steps)
{
    LPDIRECTSOUNDBUFFER b = test_create_placed_voice(&mono, FLT_MAX);
    if (!b)
        return 0;
    static int16_t steady = 24000;
    IDirectSoundBuffer_SetBufferData(b, &steady, sizeof(steady));
    for (unsigned i = 0; steps[i]; ++i) {
        unsigned length = sound_block_frames;
        switch (steps[i]) {
        case 'L': case 'R':
            place_voice(b, positions[steps[i] == 'L' ? 1 : 2]);
            length /= 4;
            break;
        case 'F': IDirectSoundBuffer_SetPosition(b, 0, 0, .5f, DS3D_IMMEDIATE); break;
        case 'B': IDirectSoundBuffer_SetPosition(b, 0, 0, -.5f, DS3D_IMMEDIATE); break;
        case 'N': IDirectSoundBuffer_SetPosition(b, 0, 0, -.49f, DS3D_IMMEDIATE); break;
        case 'U': IDirectSoundBuffer_SetPosition(b, 0, -1, 0, DS3D_IMMEDIATE); break;
        default:
            IDirectSoundBuffer_Release(b);
            return 0;
        }
        if (!i)
            IDirectSoundBuffer_Play(b, 0, 0, play_looping);
        test_at_frame(test_mix_frame() + length);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

/* Runs the selected test on a new device and returns the program's exit
   status, 0 on success or 1 on failure. Most modes use the same sequence
   of samples. "ears" uses clicks, "noise" and "both" play one band at
   a time, and "walk", "inherited" and "pass" use steady levels. */
static int run(int light, int turned, enum play_mode mode, const char *steps)
{
    int room = mode == room_echo || mode == lost_sources;
    int fixed = mode == fixed_source || room;
    test_fill_level_samples(sound, frames);
    test_fill_level_samples(long_sound, sizeof(long_sound) / sizeof(long_sound[0]));
    test_fill_level_samples(pace_sound, sizeof(pace_sound) / sizeof(pace_sound[0]));
    test_clock(0);
    LPDIRECTSOUND device = NULL;
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !device) {
        printf("FAIL no device\n");
        return 1;
    }
    /* as the game's start-up does, after the device is made */
    if (light)
        DirectSoundUseLightHRTF4Channel();
    DWORD config = 0xffffffff;
    HRESULT answer = IDirectSound_GetSpeakerConfig(device, &config);
    printf("SPEAKERS %ld %lu\n", (long)answer, (unsigned long)config);
    if (room) {
        if (!test_load_reflection()) {
            printf("FAIL no room\n");
            return 1;
        }
        printf("ROOM %d %d\n", first_room_effect, test_room_delay);
    }
    IDirectSound_SetPosition(device, 0, 0, 0, DS3D_IMMEDIATE);
    if (turned)
        IDirectSound_SetOrientation(device, 1, 0, 0, 0, 1, 0, DS3D_IMMEDIATE);
    else
        IDirectSound_SetOrientation(device, 0, 0, 1, 0, 1, 0, DS3D_IMMEDIATE);
    int has_played = 1;
    if (mode == ear_clicks) {
        has_played = play_clicks(device);
    } else if (mode == band_noise || mode == both_paths) {
        has_played = play_noise(mode == both_paths);
    } else if (mode == pass_by) {
        has_played = play_pass(device);
    } else if (mode == walk) {
        has_played = play_walk(steps);
    } else if (mode == endings) {
        has_played = play_endings();
    } else if (mode == stop_input || mode == flush_stream || mode == refill) {
        has_played = play_stream(device, mode);
    } else if (mode == pacing_source) {
        has_played = play_pacing(device);
    } else if (mode == inherited_voice) {
        has_played = play_inherited(device);
    } else if (!fixed) {
        printf("MOVING %d %d\n", move_steps, step_frames);
        has_played = play_moving(device, mode);
    }
    if (!has_played) {
        printf("FAIL no buffer\n");
        return 1;
    }
    static const float nowhere[] = {HUGE_VALF, 0, 0}, near[] = {0, 0, 2}, here[] = {0, 0, 0};
    if (mode == lost_sources) {
        int played = play_at(nowhere, room_gap_ms, FLT_MAX);
        played += play_at(near, room_gap_ms, HUGE_VALF);
        test_set_reflection(HUGE_VALF);
        played += play_at(here, room_gap_ms, FLT_MAX);
        test_set_reflection(0);
        if (played != 3) {
            printf("FAIL no buffer\n");
            return 1;
        }
    }
    for (unsigned i = 0; fixed && i < position_count; ++i) {
        printf("POSITION %u %.9g %.9g %.9g\n", i, positions[i][0], positions[i][1], positions[i][2]);
        if (!play_at(positions[i], room ? room_gap_ms : gap_ms, FLT_MAX)) {
            printf("FAIL no buffer %u\n", i);
            return 1;
        }
    }
    IDirectSound_Release(device);
    return 0;
}

int main(int argc, char **argv)
{
    enum play_mode mode = parse_mode(argc == 4 ? argv[3] : NULL);
    if ((argc != 3 && argc != 4) ||
        (strcmp(argv[1], "light") && strcmp(argv[1], "plain")) ||
        (strcmp(argv[2], "ahead") && strcmp(argv[2], "turned")) ||
        mode == invalid_mode) {
        printf("usage: positions_test light|plain ahead|turned "
               "[ears|noise|both|pass|walk:STEPS|endings|stop_input|flush|refill|room|lost|"
               "moving|turning|restarting|stopping|pacing|inherited]\n");
        return 2;
    }
    const char *steps = mode == walk ? argv[3] + strlen("walk:") : NULL;
    int code = run(!strcmp(argv[1], "light"), !strcmp(argv[2], "turned"), mode, steps);
    printf("DONE\n");
    fflush(stdout);
    return code;
}
