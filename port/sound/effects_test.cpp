/* Effects map sizes, shared state bytes, reverb settings and image reload. */
#include "checks.h"

int main()
{
    LPDIRECTSOUND sound = open_device();
    DSEFFECTIMAGELOC location = {9, 10};
    LPDSEFFECTIMAGEDESC image = NULL;
    HRESULT hr = XAudioDownloadEffectsImage("DSPImage", &location, XAUDIO_DOWNLOADFX_XBESECTION, &image);
    CHECK(XAudioDownloadEffectsImage, SUCCEEDED(hr) && image && image->dwEffectCount == 15);
    if (!image) return finish();
    CHECK(XAudioDownloadEffectsImage, !memcmp(test_location(), &location, sizeof(location)));
    for (DWORD i = 0; i < image->dwEffectCount; ++i)
        CHECK(XAudioDownloadEffectsImage, image->aEffectMaps[i].lpvStateSegment &&
              image->aEffectMaps[i].dwStateSize * 4 >= 60);
    DWORD state[15] = {};
    IDirectSound_GetEffectData(sound, 1, 0, state, sizeof(state));
    CHECK(IDirectSound_GetEffectData, state[6] == 0xc00 + 32 * 13);

    DWORD words[2] = {0xf1324354, 0xe6758a9b};
    BYTE *map = (BYTE *)image->aEffectMaps[4].lpvStateSegment;
    IDirectSound_SetEffectData(sound, 4, 0x20, words, 8, DSFX_IMMEDIATE);
    CHECK(IDirectSound_SetEffectData, !memcmp(map + 0x20, words, 8) && map[0x1f] == 0 && map[0x28] == 0);
    memset(state, 0xff, sizeof(state));
    IDirectSound_GetEffectData(sound, 4, 0x21, state, 6);
    CHECK(IDirectSound_GetEffectData, !memcmp(state, map + 0x21, 6) && ((BYTE *)state)[6] == 0xff);
    DWORD last = image->aEffectMaps[4].dwStateSize * 4 - 4;
    IDirectSound_SetEffectData(sound, 4, last, words, 4, DSFX_IMMEDIATE);
    IDirectSound_SetEffectData(sound, 4, last, words + 1, 8, DSFX_IMMEDIATE);
    CHECK(IDirectSound_SetEffectData, !memcmp(map + last, words, 4));
    IDirectSound_GetEffectData(sound, 5, 0x20, state, 8);
    CHECK(IDirectSound_GetEffectData, !state[0] && !state[1]);
    IDirectSound_GetEffectData(sound, 4, ~0ul, state, 8);
    CHECK(IDirectSound_GetEffectData, !state[0] && !state[1]);

    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION reverb = {};
    reverb.effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
    reverb.I3DL2Reverb.lRoom = -600;
    reverb.I3DL2Reverb.flDecayTime = 3.5f;
    reverb.I3DL2Reverb.flHFReference = 8000;
    XAudioSetEffectData(9, &reverb, NULL);
    CHECK(XAudioSetEffectData, !memcmp(test_effect(9), &reverb, sizeof(reverb)) && test_effect(10)->effectType == 0);
    reverb.I3DL2Reverb.lRoom = -100;
    CHECK(XAudioSetEffectData, test_effect(9)->I3DL2Reverb.lRoom == -600);
    LPDSEFFECTIMAGEDESC again = NULL;
    hr = XAudioDownloadEffectsImage("DSPImage", &location, XAUDIO_DOWNLOADFX_XBESECTION, &again);
    CHECK(XAudioDownloadEffectsImage, SUCCEEDED(hr) && again == image && again->aEffectMaps[4].lpvStateSegment == map &&
          !map[0x20] && !test_effect(9)->effectType);
    test_watch_free(image);
    IDirectSound_Release(sound);
    CHECK(IDirectSound_Release, test_freed() == 1);
    return finish();
}
