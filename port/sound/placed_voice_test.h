/* Makes a sound with a place of its own, for the tests in C that ask how loud it is in each speaker. It is apart from
   checks.h because observe_test.c includes that and is also built for 64-bit ARM. There the game's records hold addresses
   as numbers (port/platform/game_address.h), and the code below puts pointers in such records. */
#ifndef PORT_SOUND_PLACED_VOICE_TEST_H
#define PORT_SOUND_PLACED_VOICE_TEST_H
#include "checks.h"
#include <float.h>

/* Makes a 3D buffer for sound in FORMAT, routed to the four corner speakers and the rooms. Returns NULL if it cannot
   be created. The caller releases it. FARTHEST is its maximum distance. FLT_MAX keeps the sound at full level at every
   distance. With any other value the level falls with distance from 1 on. */
static inline LPDIRECTSOUNDBUFFER test_create_placed_voice(WAVEFORMATEX *format, float farthest)
{
    DSMIXBINVOLUMEPAIR pairs[] = {{bin_front_left, 0}, {bin_rear_left, 0}, {bin_front_right, 0},
                                  {bin_rear_right, 0}, {bin_rooms, 0}};
    DSMIXBINS routes = {sizeof(pairs) / sizeof(pairs[0]), pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_CTRL3D, 0, format, NULL, 0};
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

#endif
