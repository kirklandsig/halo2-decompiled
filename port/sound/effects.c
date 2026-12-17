/* Own the effects image, its writable maps and the two programmed rooms. */
#include "state.h"
#include <stddef.h>
#include <stdlib.h>

void sound_image_dispose(void)
{
    if (sound_device.image) {
        sound_room_reset(sound_device.image);
        free(sound_device.image->descriptor);
        free(sound_device.image);
        sound_device.image = NULL;
    }
}

/* function_191300 and function_1915f0 request the named section and supply
   indices 9 and 10. The voice layer borrows the returned descriptor. */
ENTRY(XAudioDownloadEffectsImage, 16);
HRESULT WINAPI XAudioDownloadEffectsImage(const char *name, const DSEFFECTIMAGELOC *location,
                                          DWORD flags, LPDSEFFECTIMAGEDESC *out)
{
    if (!out)
        return E_FAIL;
    *out = NULL;
    if (!name || !location)
        return E_FAIL;
    sound_lock();
    struct sound_image *image = sound_device.image;
    if (!image) {
        image = calloc(1, sizeof(*image));
        if (image)
            image->descriptor = calloc(1, offsetof(DSEFFECTIMAGEDESC, aEffectMaps) +
                                           effect_count * sizeof(port_dseffectmap));
        if (!image || !image->descriptor) {
            free(image);
            sound_unlock();
            return E_FAIL;
        }
        sound_device.image = image;
    } else {
        sound_room_reset(image);
        memset(image->settings, 0, sizeof(image->settings));
        memset(image->state, 0, sizeof(image->state));
    }
    image->location = *location;
    image->flags = flags;
    image->descriptor->dwEffectCount = effect_count;
    for (unsigned i = 0; i < effect_count; ++i) {
        port_dseffectmap *map = &image->descriptor->aEffectMaps[i];
        map->lpvStateSegment = image->state[i];
        map->dwStateSize = state_bytes / sizeof(DWORD);
    }
    /* function_191420 reads word six of effect one as a bin address.
       function_1914f0 gives its effect name bin 13. */
    image->state[1][6] = 0xc00 + 13 * 32;
    *out = image->descriptor;
    sound_unlock();
    return S_OK;
}

static int in_range(LPDIRECTSOUND sound, DWORD effect, DWORD offset, DWORD size)
{
    return sound && sound->image && effect < effect_count &&
           offset <= state_bytes && size <= state_bytes - offset;
}

/* function_191300 reads eight bytes at offset 0x20. function_191420 reads
   an entire sixty-byte state header from the same memory as the map. */
ENTRY(IDirectSound_GetEffectData, 20);
void WINAPI IDirectSound_GetEffectData(LPDIRECTSOUND sound, DWORD effect, DWORD offset, void *out, DWORD size)
{
    if (!out)
        return;
    sound_lock();
    if (in_range(sound, effect, offset, size))
        memmove(out, (BYTE *)sound->image->state[effect] + offset, size);
    else
        memset(out, 0, size);
    sound_unlock();
}

/* function_21f960 compares against the exposed map before writing. The
   driver's four eight-byte voice updates must be visible there as well. */
ENTRY(IDirectSound_SetEffectData, 24);
void WINAPI IDirectSound_SetEffectData(LPDIRECTSOUND sound, DWORD effect, DWORD offset,
                                       const void *data, DWORD size, DWORD apply)
{
    sound_lock();
    if (data && in_range(sound, effect, offset, size))
        memmove((BYTE *)sound->image->state[effect] + offset, data, size);
    sound_unlock();
}

/* function_21ece0 builds type 12 and its reverb values on the stack.
   function_21f960 can send that same description from a tagged block. */
ENTRY(XAudioSetEffectData, 12);
void WINAPI XAudioSetEffectData(DWORD effect, LPCDSFX_HIGH_LEVEL_EFFECT_DESCRIPTION desc, void *reserved)
{
    sound_lock();
    if (sound_device.image && desc && effect < effect_count) {
        DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *saved = &sound_device.image->settings[effect];
        if (desc->effectType == DSFX_EFFECT_TYPE_I3DL2REVERB)
            *saved = *desc;
        else
            *saved = (DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION){.effectType = desc->effectType};
        sound_room_set(sound_device.image, effect);
    }
    sound_unlock();
}
