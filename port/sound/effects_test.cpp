/* Effects map sizes, shared state bytes, reverb settings and image reload. */
#include "checks.h"
#include "sound_effects_image.h"

int main()
{
    LPDIRECTSOUND sound = open_device();
    enum { header_bytes = 60, input_bin_word = 6, expected_bin = 13 };
    enum { first_bin_address = 0xc00, words_per_bin = 32 };
    DSEFFECTIMAGELOC location = {_image_effect_first_reverb, _image_effect_crosstalk};
    LPDSEFFECTIMAGEDESC image = NULL;
    HRESULT hr = XAudioDownloadEffectsImage("DSPImage", &location, XAUDIO_DOWNLOADFX_XBESECTION, &image);
    CHECK(XAudioDownloadEffectsImage, SUCCEEDED(hr) && image && image->dwEffectCount == k_image_effect_count);
    if (!image) return finish();
    CHECK(XAudioDownloadEffectsImage, !memcmp(test_location(), &location, sizeof(location)));
    for (DWORD i = 0; i < image->dwEffectCount; ++i)
        CHECK(XAudioDownloadEffectsImage, image->aEffectMaps[i].lpvStateSegment &&
              image->aEffectMaps[i].dwStateSize * sizeof(DWORD) >= header_bytes);
    DWORD state[header_bytes / sizeof(DWORD)] = {};
    IDirectSound_GetEffectData(sound, _image_effect_extra_voice, 0, state, sizeof(state));
    CHECK(IDirectSound_GetEffectData, state[input_bin_word] == first_bin_address + words_per_bin * expected_bin);

    DWORD words[2] = {0xf1324354, 0xe6758a9b};
    BYTE *map = (BYTE *)image->aEffectMaps[_image_effect_front_left].lpvStateSegment;
    IDirectSound_SetEffectData(sound, _image_effect_front_left, 0x20, words, 8, DSFX_IMMEDIATE);
    CHECK(IDirectSound_SetEffectData, !memcmp(map + 0x20, words, 8) && map[0x1f] == 0 && map[0x28] == 0);
    memset(state, 0xff, sizeof(state));
    IDirectSound_GetEffectData(sound, _image_effect_front_left, 0x21, state, 6);
    CHECK(IDirectSound_GetEffectData, !memcmp(state, map + 0x21, 6) && ((BYTE *)state)[6] == 0xff);
    DWORD last = image->aEffectMaps[_image_effect_front_left].dwStateSize * sizeof(DWORD) - sizeof(DWORD);
    IDirectSound_SetEffectData(sound, _image_effect_front_left, last, words, 4, DSFX_IMMEDIATE);
    IDirectSound_SetEffectData(sound, _image_effect_front_left, last, words + 1, 8, DSFX_IMMEDIATE);
    CHECK(IDirectSound_SetEffectData, !memcmp(map + last, words, 4));
    IDirectSound_GetEffectData(sound, _image_effect_front_right, 0x20, state, 8);
    CHECK(IDirectSound_GetEffectData, !state[0] && !state[1]);
    IDirectSound_GetEffectData(sound, _image_effect_front_left, ~0ul, state, 8);
    CHECK(IDirectSound_GetEffectData, !state[0] && !state[1]);

    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION reverb = {};
    reverb.effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
    reverb.I3DL2Reverb.lRoom = -600;
    reverb.I3DL2Reverb.flDecayTime = 3.5f;
    reverb.I3DL2Reverb.flHFReference = 8000;
    XAudioSetEffectData(location.dwI3DL2ReverbIndex, &reverb, NULL);
    CHECK(XAudioSetEffectData, !memcmp(test_effect(location.dwI3DL2ReverbIndex), &reverb, sizeof(reverb)) &&
          test_effect(location.dwCrosstalkIndex)->effectType == 0);
    reverb.I3DL2Reverb.lRoom = -100;
    CHECK(XAudioSetEffectData, test_effect(location.dwI3DL2ReverbIndex)->I3DL2Reverb.lRoom == -600);
    LPDSEFFECTIMAGEDESC again = NULL;
    hr = XAudioDownloadEffectsImage("DSPImage", &location, XAUDIO_DOWNLOADFX_XBESECTION, &again);
    CHECK(XAudioDownloadEffectsImage, SUCCEEDED(hr) && again == image &&
          again->aEffectMaps[_image_effect_front_left].lpvStateSegment == map &&
          !map[0x20] && !test_effect(location.dwI3DL2ReverbIndex)->effectType);
    test_watch_free(image);
    IDirectSound_Release(sound);
    CHECK(IDirectSound_Release, test_freed() == 1);
    return finish();
}
