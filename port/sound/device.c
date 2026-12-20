/* Device creation, listener settings, frame work and teardown. */
#include "state.h"

struct IDirectSound sound_device;
ENTRY(IDirectSoundBuffer_Release, 4);

/* function_21ec00 reloads the effects after a reset. The native mixer has no processor resets. */
DWORD g_dwDirectSoundDeltaPanicCount;

/* function_21e4b0 asks for the default device and tests the signed result. */
ENTRY(DirectSoundCreate, 12);
HRESULT WINAPI DirectSoundCreate(void *device, LPDIRECTSOUND *sound, void *outer)
{
    if (!sound)
        return E_FAIL;
    sound_lock();
    sound_mix_start();
    *sound = &sound_device;
    ++sound_device.references;
    sound_unlock();
    return S_OK;
}

/* function_21e4b0 reserves four words and tests success before configuring the listener. */
ENTRY(IDirectSound_GetCaps, 8);
HRESULT WINAPI IDirectSound_GetCaps(LPDIRECTSOUND sound, DSCAPS *caps)
{
    if (!sound || !caps)
        return E_FAIL;
    memset(caps, 0, sizeof(*caps));
    return S_OK;
}

/* sound_driver_query_surround selects the ordinary output path for zero
   flags, and surround when the low word is 2 and bit 16 is set: so six
   speakers (HALO2_PORT_SOUND_CHANNELS=6, set when the device opened its
   output) answer that, and the game routes its effects and its sends for
   them as it does with surround speakers. */
ENTRY(IDirectSound_GetSpeakerConfig, 8);
HRESULT WINAPI IDirectSound_GetSpeakerConfig(LPDIRECTSOUND sound, DWORD *config)
{
    if (!sound || !config)
        return E_FAIL;
    *config = sound_output_channels() == 6 ? 0x10000 | 2 : 0;
    return S_OK;
}

/* function_21e4b0 sets the listener distance scale to 3.048 and checks success. */
ENTRY(IDirectSound_SetDistanceFactor, 12);
HRESULT WINAPI IDirectSound_SetDistanceFactor(LPDIRECTSOUND sound, float factor, DWORD apply)
{
    SPATIAL_WRITE(sound, listener, distance, factor, apply);
    return S_OK;
}

/* function_21e4b0 disables listener Doppler immediately and checks success. */
ENTRY(IDirectSound_SetDopplerFactor, 12);
HRESULT WINAPI IDirectSound_SetDopplerFactor(LPDIRECTSOUND sound, float factor, DWORD apply)
{
    SPATIAL_WRITE(sound, listener, doppler, factor, apply);
    return S_OK;
}

/* function_21e4b0 defers the listener rolloff until the settings commit. */
ENTRY(IDirectSound_SetRolloffFactor, 12);
void WINAPI IDirectSound_SetRolloffFactor(LPDIRECTSOUND sound, float factor, DWORD apply)
{
    SPATIAL_WRITE(sound, listener, rolloff, factor, apply);
}

/* function_21f490 checks bins 0 through 31 and supplies headroom from 0 through 7. */
ENTRY(IDirectSound_SetMixBinHeadroom, 12);
void WINAPI IDirectSound_SetMixBinHeadroom(LPDIRECTSOUND sound, DWORD bin, DWORD headroom)
{
    if (bin < 32)
        STORE(sound->headroom[bin], headroom);
}

/* function_21e4b0 selects this spatial mode before loading the effects. */
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
void WINAPI DirectSoundUseLightHRTF4Channel(void)
{
    STORE(sound_device.light_spatial, 1);
}

/* function_220790 has already converted the listener to the device axes. */
ENTRY(IDirectSound_SetPosition, 20);
void WINAPI IDirectSound_SetPosition(LPDIRECTSOUND sound, float x, float y, float z, DWORD apply)
{
    struct sound_vector value = {x, y, z};
    SPATIAL_WRITE(sound, listener, position, value, apply);
}

/* function_220790 supplies the forward vector first and the up vector second. */
ENTRY(IDirectSound_SetOrientation, 32);
void WINAPI IDirectSound_SetOrientation(LPDIRECTSOUND sound, float x, float y, float z,
                                        float ux, float uy, float uz, DWORD apply)
{
    sound_lock();
    sound->staged.forward = (struct sound_vector){x, y, z};
    sound->staged.up = (struct sound_vector){ux, uy, uz};
    if (apply == DS3D_IMMEDIATE) {
        sound->listener.forward = sound->staged.forward;
        sound->listener.up = sound->staged.up;
    }
    sound_unlock();
}

/* function_21ec00 services playback before testing each channel for its final stop. */
ENTRY(DirectSoundDoWork, 0);
void WINAPI DirectSoundDoWork(void)
{
    sound_pump();
}

/* function_21ee80 commits listener and source changes after its environment
   update, once a frame of the game: the frames between two commits are the
   game's pace, which a placed voice's glide goes by when the voice has no
   pace of its own (routing.c). */
ENTRY(IDirectSound_CommitDeferredSettings, 4);
void WINAPI IDirectSound_CommitDeferredSettings(LPDIRECTSOUND sound)
{
    sound_lock();
    sound->pace = sound->frame - sound->committed_at;
    sound->committed_at = sound->frame;
    sound->listener = sound->staged;
    for (LPDIRECTSOUNDBUFFER b = sound->buffers; b; b = b->next)
        b->spatial = b->staged;
    sound_unlock();
}

/* function_21f430 starts every stream armed for this instant with one clock reading. */
ENTRY(IDirectSound_SynchPlayback, 4);
void WINAPI IDirectSound_SynchPlayback(LPDIRECTSOUND sound)
{
    sound_lock();
    sound_stream_sync();
    sound_unlock();
}

/* function_21eae0 releases voices and streams first. Its effects, submixes
   and impulse buffers have no separate releases at shutdown. */
ENTRY(IDirectSound_Release, 4);
void WINAPI IDirectSound_Release(LPDIRECTSOUND sound)
{
    sound_lock();
    if (sound && sound->references && --sound->references == 0) {
        sound_mix_stop();
        while (sound->streams)
            sound_stream_release(sound->streams);
        while (sound->buffers)
            IDirectSoundBuffer_Release(sound->buffers);
        sound_image_dispose();
        memset(sound, 0, sizeof(*sound));
    }
    sound_unlock();
}
