/* Device startup as called by the driver, including deferred listener state. */
#include "checks.h"
#include "sound_mixbins.h"

int main()
{
    LPDIRECTSOUND sound = open_device();
    if (!sound) return finish();
    CHECK(DirectSoundCreate, test_device_references() == 1);
    CHECK(DirectSoundCreate, FAILED(DirectSoundCreate(NULL, NULL, NULL)));

    struct { DWORD before; DSCAPS caps; DWORD after; } bounded;
    memset(&bounded, 0xff, sizeof(bounded));
    CHECK(IDirectSound_GetCaps, SUCCEEDED(sound->GetCaps(&bounded.caps)));
    DSCAPS empty = {};
    CHECK(IDirectSound_GetCaps, !memcmp(&bounded.caps, &empty, sizeof(empty)) &&
          bounded.before == ~0ul && bounded.after == ~0ul);
    DWORD config = ~0ul;
    CHECK(IDirectSound_GetSpeakerConfig, SUCCEEDED(sound->GetSpeakerConfig(&config)) && config == 0);

    const listener_settings *listener = test_listener();
    CHECK(IDirectSound_SetDistanceFactor, SUCCEEDED(sound->SetDistanceFactor(3.048f, DS3D_IMMEDIATE)) &&
          listener->distance == 3.048f);
    CHECK(IDirectSound_SetDopplerFactor, SUCCEEDED(sound->SetDopplerFactor(0.25f, DS3D_IMMEDIATE)) &&
          listener->doppler == 0.25f);
    sound->SetRolloffFactor(2.5f, DS3D_DEFERRED);
    CHECK(IDirectSound_SetRolloffFactor, listener->rolloff == 0.0f);
    sound->CommitDeferredSettings();
    CHECK(IDirectSound_SetRolloffFactor, listener->rolloff == 2.5f);
    enum { headroom_settings = 8 };
    for (DWORD bin = 0; bin < k_mixbin_count; ++bin)
        sound->SetMixBinHeadroom(bin, bin % headroom_settings);
    bool levels = true;
    for (DWORD bin = 0; bin < k_mixbin_count; ++bin)
        levels = levels && test_bin_headroom(bin) == bin % headroom_settings;
    CHECK(IDirectSound_SetMixBinHeadroom, levels);
    DirectSoundUseLightHRTF4Channel();
    CHECK(DirectSoundUseLightHRTF4Channel, test_places_and_glides() == 1);

    LPDIRECTSOUND again = open_device();
    CHECK(DirectSoundCreate, again == sound && test_device_references() == 2);
    IDirectSound_Release(again);
    CHECK(IDirectSound_Release, test_device_references() == 1 && listener->rolloff == 2.5f);
    IDirectSound_Release(sound);
    CHECK(IDirectSound_Release, !test_device_references() && !test_places_and_glides());
    return finish();
}
