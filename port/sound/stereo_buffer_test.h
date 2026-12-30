/* Stereo at the device's rate for the clock and device order tests.
   These tests use native pointers in the game's buffer descriptor. */
#ifndef PORT_SOUND_STEREO_BUFFER_TEST_H
#define PORT_SOUND_STEREO_BUFFER_TEST_H
#include "checks.h"

ENTRY(IDirectSoundBuffer_SetBufferData, 12);

enum { stereo_frame_bytes = 2 * sizeof(int16_t) };
static WAVEFORMATEX test_stereo = {WAVE_FORMAT_PCM, 2, sound_output_rate,
    stereo_frame_bytes * sound_output_rate, stereo_frame_bytes, 16, 0};

static inline LPDIRECTSOUNDBUFFER test_stereo_buffer(int16_t *samples, unsigned frames)
{
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &test_stereo, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (b) {
        IDirectSoundBuffer_SetHeadroom(b, 0);
        IDirectSoundBuffer_SetBufferData(b, samples, frames * test_stereo.nBlockAlign);
    }
    return b;
}

#endif
