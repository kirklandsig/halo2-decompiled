/* How loud the rooms' echo comes back (reverb.c), for test.py. The room's
   four returns are made as the driver makes them (bins 15 to 18 to the
   positional bins 6 to 9). The first room is at full level for noise and clicks.
   One voice plays into the rooms' bin 10 and, for the six-channel recording,
   the center speaker's bin 2:

     echo_test KIND DECAY_MS

   "noise" and "rumble" play six seconds of noise. "rumble" removes most
   of the sound above 35 Hz. "early" and "late" play a one-sample click
   at the start of a one-second recording. The room gives back only its
   early reflections for "early" and only its late field for every other KIND.
   The device is on the test clock with the output and the channels the
   environment names and gets the game's work call every 10 ms. It prints
   ECHO (the sound's frames, the delays of the first reflection and of the
   late field in frames) and DONE. It builds for Linux.

   For "room", "diffusion" and "off", change the room as a short tone
   ends. The room level is -12 dB, as in test_numbers.py's ROOM.
   Repeat the tone at 800 ms. "plain" keeps the original room.
   "no-diffusion" turns diffusion off at the end of the first tone and leaves it off. */
#include "checks.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, step_ms = 10, most_ms = 6000, click_ms = 1000, returns = 4,
       first_return = 15, first_positional = bin_front_left,
       early_frames = 7 * rate / 1000, late_frames = 11 * rate / 1000, level = 4096, rumble_hz = 35 };

static int16_t sound[most_ms * (rate / 1000)];

static void fill_noise(const char *kind, unsigned frames)
{
    double part = 1 - exp(-2 * 3.14159265358979323846 * rumble_hz / rate), kept[4] = {0};
    uint32_t noise = 12345;
    for (unsigned i = 0; i < frames; ++i) {
        noise = noise * 1103515245u + 12345u;
        double v = (double)(noise >> 16 & (2 * level - 1)) - level; /* its mean is near zero: a room keeps that longest */
        if (!strcmp(kind, "rumble")) {
            for (unsigned k = 0; k < 4; ++k)
                v = kept[k] += part * (v - kept[k]);
            v *= 16; /* the filter leaves little of the noise */
        }
        sound[i] = (int16_t)lrint(v);
    }
}

/* test_numbers.py checks the echo between the two bursts and after the second. */
enum { change_ms = 100, restore_ms = 130, repeat_ms = 800 };

static void fill_bursts(void)
{
    const unsigned period = rate / 120;
    for (unsigned i = 0; i < change_ms * (rate / 1000); ++i) {
        int16_t v = (int16_t)lrint(level * sin(2 * 3.14159265358979323846 * i / period));
        sound[i] = sound[repeat_ms * (rate / 1000) + i] = v;
    }
}

/* Change a copy so we can restore the original settings without reloading
   the effects image. Reloading would empty the room. */
static void change_room(const char *kind, port_dsi3dl2reverb room)
{
    if (!strcmp(kind, "room")) {
        room.flDecayTime = .1f;
        room.flDensity = 50;
        room.flReverbDelay = .012f;
    } else if (!strcmp(kind, "off"))
        room.lRoom = sound_silent;
    else if (!strcmp(kind, "diffusion") || !strcmp(kind, "no-diffusion"))
        room.flDiffusion = 0;
    else
        return;
    test_set_room(first_room_effect, &room);
}

static LPDIRECTSOUNDBUFFER room_return(unsigned number)
{
    DSMIXBINVOLUMEPAIR pair = {first_positional + number, 0};
    DSMIXBINS bins = {1, &pair};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_FXIN2, 0, NULL, &bins, first_return + number};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (b)
        IDirectSoundBuffer_Play(b, 0, 0, 0);
    return b;
}

int main(int argc, char **argv)
{
    if (argc != 3 || atoi(argv[2]) <= 0) {
        printf("usage: echo_test noise|rumble|late|early|room|diffusion|off|plain|no-diffusion DECAY_MS\n");
        return 2;
    }
    const char *kind = argv[1];
    int early = !strcmp(kind, "early");
    int click = early || !strcmp(kind, "late");
    int bursts = !click && strcmp(kind, "noise") && strcmp(kind, "rumble");
    unsigned lasts_ms = bursts ? 2 * repeat_ms : click ? click_ms : most_ms;
    unsigned frames = lasts_ms * (rate / 1000);
    if (click)
        sound[0] = 3 * level;
    else if (bursts)
        fill_bursts();
    else
        fill_noise(kind, frames);
    test_clock(1000);
    LPDIRECTSOUND device = NULL;
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !device ||
        !test_load_effects(first_room_effect)) {
        printf("FAIL no device or no room\n");
        return 1;
    }
    port_dsi3dl2reverb room = {
        .lRoom = bursts ? -1200 : 0, .flDecayTime = (float)atoi(argv[2]) / 1000, .flDecayHFRatio = 1,
        .lReflections = early ? 0 : sound_silent, .flReflectionsDelay = (float)early_frames / rate,
        .lReverb = early ? sound_silent : 0, .flReverbDelay = (float)(late_frames - early_frames) / rate,
        .flDiffusion = 100, .flDensity = 100, .flHFReference = 5000};
    test_set_room(first_room_effect, &room);
    LPDIRECTSOUNDBUFFER made[returns + 1] = {NULL};
    for (unsigned i = 0; i < returns; ++i)
        made[i] = room_return(i);
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pairs[2] = {{bin_rooms, 0}, {bin_center, 0}};
    DSMIXBINS bins = {sound_output_channels() == 6 ? 2 : 1, pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, &bins, 0};
    DirectSoundCreateBuffer(&desc, &made[returns]);
    for (unsigned i = 0; i <= returns; ++i)
        if (!made[i]) {
            printf("FAIL no buffer %u\n", i);
            return 1;
        }
    IDirectSoundBuffer_SetHeadroom(made[returns], 0);
    IDirectSoundBuffer_SetBufferData(made[returns], sound, frames * sizeof(sound[0]));
    IDirectSoundBuffer_Play(made[returns], 0, 0, 0);
    for (unsigned ms = step_ms; ms <= lasts_ms; ms += step_ms) {
        test_advance(step_ms);
        DirectSoundDoWork();
        if (bursts && ms == change_ms)
            change_room(kind, room);
        if (ms == restore_ms && (!strcmp(kind, "diffusion") || !strcmp(kind, "off")))
            test_set_room(first_room_effect, &room);
    }
    for (unsigned i = 0; i <= returns; ++i)
        IDirectSoundBuffer_Release(made[i]);
    IDirectSound_Release(device);
    printf("ECHO %u %d %d\nDONE\n", frames, early_frames, late_frames);
    return 0;
}
