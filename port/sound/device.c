/* Device creation, listener settings, frame work and teardown. */
#include "state.h"

struct IDirectSound sound_device;
ENTRY(IDirectSoundBuffer_Release, 4);

/* How often the console's sound processor was reset. It stays 0 here, since the native mixer has no
   processor resets. sound_driver_begin_frame reloads the effects when it changes. */
DWORD g_sound_processor_restart_count;

/* Starts the mixer and returns a reference to the shared sound device.
   Returns E_FAIL if the caller supplies no output pointer.
   sound_driver_initialize asks for the default device and tests the signed result. */
ENTRY(DirectSoundCreate, 12);
HRESULT WINAPI DirectSoundCreate(void *device, PORT_ADDRESS(LPDIRECTSOUND) *sound, void *outer)
{
    if (!sound)
        return E_FAIL;
    sound_lock_and_mix();
    sound_mix_start();
    *sound = PORT_STORE(&sound_device);
    ++sound_device.references;
    sound_unlock();
    return S_OK;
}

/* Fills the capabilities record with zeros and returns S_OK.
   Returns E_FAIL if the device or record pointer is null.
   sound_driver_initialize reserves four words and tests success before
   configuring the listener. */
ENTRY(IDirectSound_GetCaps, 8);
HRESULT WINAPI IDirectSound_GetCaps(LPDIRECTSOUND sound, DSCAPS *caps)
{
    if (!sound || !caps)
        return E_FAIL;
    memset(caps, 0, sizeof(*caps));
    return S_OK;
}

/* Reports surround sound for six output channels and zero flags for stereo.
   Returns S_OK on success or E_FAIL if either pointer is null.
   Six channels come from HALO2_PORT_SOUND_CHANNELS=6 or speaker detection
   when the device opens its output. sound_driver_query_surround selects
   surround routing for effects and sends when the low word is 2 and
   bit 16 is set. Zero flags select ordinary routing. */
ENTRY(IDirectSound_GetSpeakerConfig, 8);
HRESULT WINAPI IDirectSound_GetSpeakerConfig(LPDIRECTSOUND sound, DWORD *config)
{
    if (!sound || !config)
        return E_FAIL;
    *config = sound_output_channels() == 6 ? 0x10000 | 2 : 0;
    return S_OK;
}

/* Sets meters per world unit immediately or at the next commit.
   With four-channel processing on six speakers, the mixer uses this scale
   to blend the front and rear pairs within half a meter horizontally.
   Returns S_OK. sound_driver_initialize sets the scale to 3.048 and checks success. */
ENTRY(IDirectSound_SetDistanceFactor, 12);
HRESULT WINAPI IDirectSound_SetDistanceFactor(LPDIRECTSOUND sound, float factor, DWORD apply)
{
    SPATIAL_WRITE(sound, listener, distance, factor, apply);
    return S_OK;
}

/* Sets the listener's Doppler factor immediately or at the next commit.
   The value is only stored: the mixer does not use it.
   Returns S_OK. sound_driver_initialize turns Doppler off with the next commit. */
ENTRY(IDirectSound_SetDopplerFactor, 12);
HRESULT WINAPI IDirectSound_SetDopplerFactor(LPDIRECTSOUND sound, float factor, DWORD apply)
{
    SPATIAL_WRITE(sound, listener, doppler, factor, apply);
    return S_OK;
}

/* Sets how quickly sound fades with distance from the listener.
   The change takes effect immediately or at the next commit. Returns S_OK.
   sound_driver_initialize turns the fading off at once and checks success. */
ENTRY(IDirectSound_SetRolloffFactor, 12);
HRESULT WINAPI IDirectSound_SetRolloffFactor(LPDIRECTSOUND sound, float factor, DWORD apply)
{
    SPATIAL_WRITE(sound, listener, rolloff, factor, apply);
    return S_OK;
}

/* Stores the headroom for bins 0 through 31 and ignores other bin numbers.
   sound_driver_set_mixbin_headroom checks the bin number and supplies
   headroom from 0 through 7. */
ENTRY(IDirectSound_SetMixBinHeadroom, 12);
void WINAPI IDirectSound_SetMixBinHeadroom(LPDIRECTSOUND sound, DWORD bin, DWORD headroom)
{
    if (bin < 32)
        STORE(sound->headroom[bin], headroom);
}

/* Enables positional sound and gradual changes in gain between settings.
   sound_driver_initialize selects this mode before loading the effects. */
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
void WINAPI DirectSoundUseLightHRTF4Channel(void)
{
    STORE(sound_device.places_and_glides, 1);
}

/* Sets the listener's position immediately or at the next commit.
   sound_driver_set_listener supplies coordinates in the device's axes. */
ENTRY(IDirectSound_SetPosition, 20);
void WINAPI IDirectSound_SetPosition(LPDIRECTSOUND sound, float x, float y, float z, DWORD apply)
{
    struct sound_vector value = {x, y, z};
    SPATIAL_WRITE(sound, listener, position, value, apply);
}

/* Sets the listener's orientation immediately or at the next commit.
   sound_driver_set_listener supplies the forward vector first and the up vector second. */
ENTRY(IDirectSound_SetOrientation, 32);
void WINAPI IDirectSound_SetOrientation(LPDIRECTSOUND sound, float x, float y, float z,
                                        float ux, float uy, float uz, DWORD apply)
{
    sound_lock_without_mixing();
    sound->staged.forward = (struct sound_vector){x, y, z};
    sound->staged.up = (struct sound_vector){ux, uy, uz};
    if (apply == DS3D_IMMEDIATE) {
        sound_mix_if_step_due();
        sound->listener.forward = sound->staged.forward;
        sound->listener.up = sound->staged.up;
    }
    sound_unlock();
}

/* Advances playback and delivers callbacks for completed packets.
   sound_driver_begin_frame calls this before checking whether channels
   with no more chunks are ready to stop. */
ENTRY(DirectSoundDoWork, 0);
void WINAPI DirectSoundDoWork(void)
{
    sound_pump();
}

/* Applies all pending listener and source settings together.
   sound_driver_end_frame calls this after updating the environment.
   The game also runs sound updates during waits. The mixer counts the audio frames between commits.
   After a long time without a change in gain, routing.c uses that
   count to time the next glide. */
ENTRY(IDirectSound_CommitDeferredSettings, 4);
void WINAPI IDirectSound_CommitDeferredSettings(LPDIRECTSOUND sound)
{
    sound_lock_and_mix();
    sound->pace = sound->frame - sound->committed_at;
    sound->committed_at = sound->frame;
    sound->listener = sound->staged;
    for (LPDIRECTSOUNDBUFFER b = sound->buffers; b; b = b->next)
        b->spatial = b->staged;
    sound_unlock();
}

/* Starts every stream that waits for a common start, all at the same output frame.
   sound_driver_synchronize_controller_streams first puts the streams of one controller into that wait. */
ENTRY(IDirectSound_SynchPlayback, 4);
void WINAPI IDirectSound_SynchPlayback(LPDIRECTSOUND sound)
{
    sound_lock_and_mix();
    sound_stream_sync();
    sound_unlock();
}

/* Drops a device reference. The last release stops the mixer, frees
   the remaining streams, buffers and effects image, and clears the device.
   sound_driver_dispose releases streams and voices, including their
   submixes, first. It has no separate releases for the effects, reverb
   returns or impulse buffers at shutdown. */
ENTRY(IDirectSound_Release, 4);
void WINAPI IDirectSound_Release(LPDIRECTSOUND sound)
{
    sound_lock_and_mix();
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
