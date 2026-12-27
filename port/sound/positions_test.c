/* Tests placed sounds, how much sound reaches the rooms and how the gains
   change as a sound moves. These are test.py's "positions", "room sends"
   and "gliding gains" tests. test_positions.py works out every expected
   sample.

   Start at run to see how each test sets up the device. play_at plays
   one sound at a fixed position. play_moving moves the sound or turns
   the listener at regular intervals. play_pacing varies the intervals.

     positions_test positions light|plain ahead|turned [MODE]

   "light" selects the game's four-channel positional processing, "plain"
   leaves it out. The listener faces +Z ("ahead") or +X ("turned"), with +Y up.
   The device is on the test clock, with the output and the channels that the
   environment names. Each voice is a 3D buffer on the bins that the game gives
   its own, with no loss over distance. Its sound is known and no sample of it
   is zero, so every channel of every frame shows the gain it was given.

   With no MODE a sound of 0.1 s plays at each of the positions below in turn,
   with 0.1 s of silence after it. MODE is one of these:

     room        the same with the first room on and 0.2 s of silence. The room
                 is one reflection at full level, 0.15 s after its input, and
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

   It prints SPEAKERS (the device's answer for its speakers), ROOM (the effect
   and the delay in frames), POSITION (its number and place), MOVING (the work
   calls and the frames of each), PACING (the work calls, their milliseconds
   and the moves) and DONE. It builds for Linux. */
#include "checks.h"
#include "routing.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
ENTRY(IDirectSound_GetSpeakerConfig, 8);
ENTRY(IDirectSound_SetPosition, 20);
ENTRY(IDirectSound_SetOrientation, 32);
ENTRY(IDirectSound_CommitDeferredSettings, 4);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_SetMixBins, 8);
ENTRY(IDirectSoundBuffer_SetPosition, 20);
ENTRY(IDirectSoundBuffer_SetMinDistance, 12);
ENTRY(IDirectSoundBuffer_SetMaxDistance, 12);
ENTRY(IDirectSoundBuffer_SetRolloffFactor, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_StopEx, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, frames = rate / 10, gap_ms = 100, room_gap_ms = 200, step_ms = 20,
       room_effect = 9, room_delay = 3 * rate / 20, move_steps = 20, move_hold = 2, turn_hold = 4,
       step_frames = rate / 1000 * step_ms, after_steps = 5 };

/* Every sound here: whole samples of 16 bits, one channel. */
static WAVEFORMATEX mono = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};

/* The positions, the listener at the origin: ahead, to each side, behind,
   between, above, below and coincident. */
static const float positions[][3] = {
    {0, 0, 2}, {-3, 0, 0}, {3, 0, 0}, {0, 0, -1}, {-1, 0, 1}, {1.5f, 0, -0.5f},
    {0, 2, 0}, {1, -1, 2}, {-2, 0.5f, -3}, {0, 0, 0},
};

/* Sample I: none zero, at least 3000 from zero, the odd ones below it. */
static int16_t sample(unsigned i)
{
    int value = (int)(3000 + (i * 7919u) % 5000u);
    return (int16_t)(i % 2 ? -value : value);
}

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
enum { pace_steps = sizeof(pace) / sizeof(pace[0]), pace_ms = 2726, position_count = 10 };

static int16_t sound[frames], long_sound[move_steps * step_frames], pace_sound[pace_ms * (rate / 1000)];

/* The listener's facings for "turning", +Y up: ahead, to each side,
   behind and between. */
static const float facings[][3] = {{0, 0, 1}, {1, 0, 0}, {0, 0, -1}, {-1, 0, 0}, {0.6f, 0, 0.8f}};

/* The first room: one reflection of its input at full level, room_delay
   frames later. ROLLOFF is its loss over distance. */
static void room_set(float rolloff)
{
    test_set_room(room_effect, &(const port_dsi3dl2reverb){
        .flDecayTime = 1, .flDecayHFRatio = 1, .flReflectionsDelay = (float)room_delay / rate, .lReverb = -10000,
        .flHFReference = 5000, .flRoomRolloffFactor = rolloff});
}

static int room_on(void)
{
    if (!test_load_effects(room_effect))
        return 0;
    room_set(0);
    return 1;
}

/* Make a mono 3D buffer on the game's four corners and room bin, or return NULL.
   FLT_MAX keeps the sound at full level at every distance. */
static LPDIRECTSOUNDBUFFER create_voice(float farthest)
{
    enum { front_left = 6, front_right = 7, rear_left = 8, rear_right = 9 };
    DSMIXBINVOLUMEPAIR pairs[] = {{front_left, 0}, {rear_left, 0}, {front_right, 0}, {rear_right, 0}, {bin_rooms, 0}};
    DSMIXBINS routes = {sizeof(pairs) / sizeof(pairs[0]), pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_CTRL3D, 0, &mono, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (!b)
        return NULL;
    IDirectSoundBuffer_SetMixBins(b, &routes);
    IDirectSoundBuffer_SetMaxDistance(b, farthest, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetMinDistance(b, farthest == FLT_MAX ? FLT_MAX : 1, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetRolloffFactor(b, farthest != FLT_MAX, DS3D_IMMEDIATE);
    return b;
}

/* Play once at one position, with GAP milliseconds of silence afterwards. */
static int play_at(const float *at, unsigned gap, float farthest)
{
    LPDIRECTSOUNDBUFFER b = create_voice(farthest);
    if (!b)
        return 0;
    IDirectSoundBuffer_SetPosition(b, at[0], at[1], at[2], DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetBufferData(b, sound, sizeof(sound));
    IDirectSoundBuffer_Play(b, 0, 0, 0);
    for (unsigned spent = 0; spent < 1000 * frames / rate + gap; spent += step_ms) {
        test_advance(step_ms);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

enum play_mode { fixed_source, room_echo, lost_sources, moving_source, turning_listener, restarting_sound,
                 stopping_sound, pacing_source, invalid_mode };

/* An omitted mode plays at each fixed position. Reject any unknown name. */
static enum play_mode parse_mode(const char *name)
{
    if (!name) return fixed_source;
    if (!strcmp(name, "room")) return room_echo;
    if (!strcmp(name, "lost")) return lost_sources;
    if (!strcmp(name, "moving")) return moving_source;
    if (!strcmp(name, "turning")) return turning_listener;
    if (!strcmp(name, "restarting")) return restarting_sound;
    if (!strcmp(name, "stopping")) return stopping_sound;
    if (!strcmp(name, "pacing")) return pacing_source;
    return invalid_mode;
}

/* These four modes move the source, turn the listener, restart the sound
   or stop and resume it. In "turning" the voice stays at (1, 0, 2).
   The other modes start playback at positions[0].
   Moves occur between work calls, so a glide begins with the next work
   call's first block of 256 frames. */
static int play_moving(LPDIRECTSOUND device, enum play_mode kind)
{
    LPDIRECTSOUNDBUFFER b = create_voice(FLT_MAX);
    if (!b)
        return 0;
    IDirectSoundBuffer_SetPosition(b, 1, 0, 2, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetBufferData(b, long_sound, sizeof(long_sound));
    for (unsigned step = 0; step < move_steps + after_steps; ++step) {
        if (step < move_steps && kind == turning_listener) {
            const float *f = facings[step / turn_hold];
            IDirectSound_SetOrientation(device, f[0], f[1], f[2], 0, 1, 0, DS3D_IMMEDIATE);
        } else if (step < move_steps && kind != moving_source) {
            if (step % turn_hold == 0) {
                const float *at = positions[step / turn_hold];
                if (kind == stopping_sound)
                    IDirectSoundBuffer_StopEx(b, 0, 0);
                else
                    IDirectSoundBuffer_SetBufferData(b, long_sound, sizeof(long_sound));
                IDirectSoundBuffer_SetPosition(b, at[0], at[1], at[2], DS3D_IMMEDIATE);
                IDirectSoundBuffer_Play(b, 0, 0, 0);
            }
        } else if (step < move_steps) {
            const float *at = positions[step / move_hold];
            IDirectSoundBuffer_SetPosition(b, at[0], at[1], at[2], DS3D_IMMEDIATE);
        }
        if (!step)
            IDirectSoundBuffer_Play(b, 0, 0, 0);
        test_advance(step_ms);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

/* "pacing": one voice through the positions, round and round. It begins 0.1 s
   after the device, so that the device's frame is not the voice's age. A move
   is made as the game makes it, deferred, with a commit before every work
   call. */
static int play_pacing(LPDIRECTSOUND device)
{
    unsigned at = 0, total = 0, moves = 0;
    for (unsigned step = 0; step < pace_steps; ++step) {
        total += pace[step].ms;
        moves += pace[step].move;
    }
    printf("PACING %d %u %u\n", pace_steps, total, moves);
    if (total != pace_ms || sizeof(positions) / sizeof(positions[0]) != position_count)
        return 0;
    LPDIRECTSOUNDBUFFER b = create_voice(FLT_MAX);
    if (!b)
        return 0;
    IDirectSoundBuffer_SetPosition(b, positions[0][0], positions[0][1], positions[0][2], DS3D_IMMEDIATE);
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

/* Runs the selected test on a new device and returns the program's exit
   status, 0 on success or 1 on failure. Every sound starts with the same
   sequence of samples and lasts as long as its mode needs. */
static int run(int light, int turned, enum play_mode mode)
{
    int room = mode == room_echo || mode == lost_sources;
    int fixed = mode == fixed_source || room;
    for (unsigned i = 0; i < frames; ++i)
        sound[i] = sample(i);
    for (unsigned i = 0; i < move_steps * step_frames; ++i)
        long_sound[i] = sample(i);
    for (unsigned i = 0; i < sizeof(pace_sound) / sizeof(pace_sound[0]); ++i)
        pace_sound[i] = sample(i);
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
        if (!room_on()) {
            printf("FAIL no room\n");
            return 1;
        }
        printf("ROOM %d %d\n", room_effect, room_delay);
    }
    IDirectSound_SetPosition(device, 0, 0, 0, DS3D_IMMEDIATE);
    if (turned)
        IDirectSound_SetOrientation(device, 1, 0, 0, 0, 1, 0, DS3D_IMMEDIATE);
    else
        IDirectSound_SetOrientation(device, 0, 0, 1, 0, 1, 0, DS3D_IMMEDIATE);
    if (mode == pacing_source) {
        if (!play_pacing(device)) {
            printf("FAIL no buffer\n");
            return 1;
        }
    } else if (!fixed) {
        printf("MOVING %d %d\n", move_steps, step_frames);
        if (!play_moving(device, mode)) {
            printf("FAIL no buffer\n");
            return 1;
        }
    }
    static const float nowhere[] = {HUGE_VALF, 0, 0}, near[] = {0, 0, 2}, here[] = {0, 0, 0};
    if (mode == lost_sources) {
        int played = play_at(nowhere, room_gap_ms, FLT_MAX) + play_at(near, room_gap_ms, HUGE_VALF);
        room_set(HUGE_VALF);
        played += play_at(here, room_gap_ms, FLT_MAX);
        room_set(0);
        if (played != 3) {
            printf("FAIL no buffer\n");
            return 1;
        }
    }
    for (unsigned i = 0; fixed && i < sizeof(positions) / sizeof(positions[0]); ++i) {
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
    enum play_mode mode = parse_mode(argc == 5 ? argv[4] : NULL);
    if ((argc != 4 && argc != 5) || strcmp(argv[1], "positions") ||
        (strcmp(argv[2], "light") && strcmp(argv[2], "plain")) ||
        (strcmp(argv[3], "ahead") && strcmp(argv[3], "turned")) ||
        mode == invalid_mode) {
        printf("usage: positions_test positions light|plain ahead|turned "
               "[room|lost|moving|turning|restarting|stopping|pacing]\n");
        return 2;
    }
    int code = run(!strcmp(argv[2], "light"), !strcmp(argv[3], "turned"), mode);
    printf("DONE\n");
    fflush(stdout);
    return code;
}
