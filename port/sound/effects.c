/* Answers the game's calls on the effects image. On the console that is the program of the sound processor: fifteen
   effects, each with its own memory. The game reads and writes some of them. The port keeps those memories
   and does not run the
   program. It passes on the settings of the two rooms (reverb.c) and of the radio's distortion (distortion.c). */
#include "routing.h"
#include <stddef.h>
#include <stdlib.h>

/* The effect that takes the radio's bin (_image_effect_extra_voice), and the kind of effect that
   sound_effect_build_component_block gives it. */
enum { radio_effect = 1, distortion_kind = 4 };

void sound_image_dispose(void)
{
    if (sound_device.image) {
        sound_room_reset(sound_device.image);
        free(sound_device.image->descriptor);
        free(sound_device.image);
        sound_device.image = NULL;
    }
}

/* Creates the effects' memories and gives through OUT a descriptor that says
   where each one is and how long. Returns S_OK, or E_FAIL if an argument is
   missing or there is no memory. The game does not own the descriptor. It
   stays valid until the device's last release. A second load gives the same
   descriptor and clears the rooms, the settings and the memories in place.
   sound_effects_load_image and sound_effects_reload_image request the
   named section and supply indices 9 (the first room's reverb) and 10 (the
   crosstalk). The port builds the maps here without reading the section. */
ENTRY(XAudioDownloadEffectsImage, 16);
HRESULT WINAPI XAudioDownloadEffectsImage(const char *name, const DSEFFECTIMAGELOC *location,
                                          DWORD flags, PORT_ADDRESS(LPDSEFFECTIMAGEDESC) *out)
{
    (void)flags;
    if (!out)
        return E_FAIL;
    *out = PORT_STORE(NULL);
    if (!name || !location)
        return E_FAIL;
    sound_lock_and_mix();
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
        memset(&image->distortion, 0, sizeof(image->distortion));
    }
    image->location = *location;
    image->descriptor->dwEffectCount = effect_count;
    for (unsigned i = 0; i < effect_count; ++i) {
        port_dseffectmap *map = &image->descriptor->aEffectMaps[i];
        map->lpvStateSegment = PORT_STORE(image->state[i]);
        map->dwStateSize = state_bytes / sizeof(DWORD);
    }
    /* sound_effects_create_input_voices reads word six of the radio's effect as a bin address.
       sound_effect_get_mixbin gives its name the same bin. */
    enum { input_bin_word = 6, first_bin_address = 0xc00, words_per_bin = 32 };
    image->state[radio_effect][input_bin_word] = first_bin_address + bin_radio * words_per_bin;
    *out = PORT_STORE(image->descriptor);
    sound_unlock();
    return S_OK;
}

static int in_range(LPDIRECTSOUND sound, DWORD effect, DWORD offset, DWORD size)
{
    return sound && sound->image && effect < effect_count &&
           offset <= state_bytes && size <= state_bytes - offset;
}

/* Copies bytes from the effect's mapped state. An invalid effect or
   range gives zeros for the whole request.
   sound_effects_load_image reads eight bytes at offset 0x20.
   sound_effects_create_input_voices reads the entire 60-byte state
   header from the same memory as the map. */
ENTRY(IDirectSound_GetEffectData, 20);
void WINAPI IDirectSound_GetEffectData(LPDIRECTSOUND sound, DWORD effect, DWORD offset, void *out, DWORD size)
{
    if (!out)
        return;
    sound_lock_and_mix();
    if (in_range(sound, effect, offset, size))
        memmove(out, (BYTE *)sound->image->state[effect] + offset, size);
    else
        memset(out, 0, size);
    sound_unlock();
}

/* Copies the supplied bytes directly into the effect's mapped state
   if the effect and byte range are valid. The apply flag has no effect.
   sound_driver_apply_effect_blocks compares against the map before writing.
   The driver's four eight-byte speaker updates must also be visible there. */
ENTRY(IDirectSound_SetEffectData, 24);
void WINAPI IDirectSound_SetEffectData(LPDIRECTSOUND sound, DWORD effect, DWORD offset,
                                       const void *data, DWORD size, DWORD apply)
{
    sound_lock_and_mix();
    if (data && in_range(sound, effect, offset, size))
        memmove((BYTE *)sound->image->state[effect] + offset, data, size);
    sound_unlock();
}

/* Saves the description of an effect. If the effect controls a room or
   distorts the radio, that changes immediately. sound_driver_set_reverb
   builds type 12 and its reverb values on the stack.
   sound_driver_apply_effect_blocks sends the radio's distortion for
   a whole effect block that selects it and is not skipped.
   DESC has to be a whole description for either. All of it is saved. */
ENTRY(XAudioSetEffectData, 12);
void WINAPI XAudioSetEffectData(DWORD effect, LPCDSFX_HIGH_LEVEL_EFFECT_DESCRIPTION desc, void *reserved)
{
    sound_lock_and_mix();
    if (sound_device.image && desc && effect < effect_count) {
        sound_device.image->settings[effect] = *desc;
        sound_room_set(sound_device.image, effect);
        if (effect == radio_effect && desc->effectType == distortion_kind)
            sound_distortion_set(&sound_device.image->distortion, desc);
    }
    sound_unlock();
}
