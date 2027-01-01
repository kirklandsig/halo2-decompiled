/* Tests when listener settings take effect and checks packet completion
   after DirectSoundDoWork. Two streams start together while a third stays paused. */
#include "checks.h"

/* Counts resets of the console's sound processor (device.c). The port has none, so it stays 0.
   If it changed, the game would load its effects again. */
extern "C" DWORD g_sound_processor_restart_count;

int main()
{
    test_clock(100);
    LPDIRECTSOUND sound = open_device();
    if (!sound) return finish();
    const listener_settings *listener = test_listener();
    IDirectSound_SetPosition(sound, 7, 11, 3, DS3D_DEFERRED);
    IDirectSound_SetOrientation(sound, 1, 2, 3, 4, 5, 6, DS3D_DEFERRED);
    CHECK(IDirectSound_CommitDeferredSettings, listener->position.x == 0 && listener->up.z == 0);
    sound->CommitDeferredSettings();
    CHECK(IDirectSound_SetPosition, listener->position.x == 7 && listener->position.y == 11 && listener->position.z == 3);
    CHECK(IDirectSound_SetOrientation, listener->forward.x == 1 && listener->forward.y == 2 &&
          listener->forward.z == 3 && listener->up.x == 4 && listener->up.y == 5 && listener->up.z == 6);
    sound->SetDopplerFactor(1, DS3D_DEFERRED);
    sound->SetDistanceFactor(2, DS3D_IMMEDIATE);
    CHECK(IDirectSound_CommitDeferredSettings, listener->distance == 2 && listener->doppler == 0);
    sound->CommitDeferredSettings();
    CHECK(IDirectSound_CommitDeferredSettings, listener->distance == 2 && listener->doppler == 1);

    /* One byte is one frame and lasts 1 ms, so each packet lasts 100 ms. The clock runs on between
       the packets. The two streams must still start together, at IDirectSound_SynchPlayback. */
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, 1, 1000, 1000, 1, 8, 0};
    LPDIRECTSOUNDSTREAM streams[3];
    BYTE samples[100] = {};
    DWORD done[3] = {}, status[3] = {};
    for (int i = 0; i < 3; ++i) {
        streams[i] = open_stream(sound, &wave, 2);
        streams[i]->Pause(i == 2 ? DSSTREAMPAUSE_PAUSE : DSSTREAMPAUSE_SYNCHPLAYBACK);
        XMEDIAPACKET packet = {samples, sizeof(samples), &done[i], &status[i], NULL, NULL};
        CHECK(test.frame, SUCCEEDED(streams[i]->Process(&packet, NULL)));
        test_advance(40);
    }
    DirectSoundDoWork();
    CHECK(DirectSoundDoWork, !done[0] && !done[1] && !done[2] && g_sound_processor_restart_count == 0);
    IDirectSound_SynchPlayback(sound);
    test_advance(99);
    DirectSoundDoWork();
    CHECK(IDirectSound_SynchPlayback, status[0] == XMEDIAPACKET_STATUS_PENDING &&
          status[1] == XMEDIAPACKET_STATUS_PENDING);
    test_advance(1);
    DirectSoundDoWork();
    CHECK(IDirectSound_SynchPlayback, done[0] == 100 && done[1] == 100 && !done[2]);
    CHECK(DirectSoundDoWork, status[0] == XMEDIAPACKET_STATUS_SUCCESS &&
          status[1] == XMEDIAPACKET_STATUS_SUCCESS && status[2] == XMEDIAPACKET_STATUS_PENDING);
    IDirectSound_Release(sound);
    CHECK(IDirectSound_Release, !test_stream_count());
    return finish();
}
