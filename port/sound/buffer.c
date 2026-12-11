/* Owned and caller-backed sample buffers, their playback cursors and sources. */
#include "state.h"
#include <math.h>
#include <stdlib.h>

static int is_mix_input(LPDIRECTSOUNDBUFFER b)
{
    return (b->flags & (DSBCAPS_MIXIN | DSBCAPS_FXIN | DSBCAPS_FXIN2)) != 0;
}

void sound_buffer_advance(LPDIRECTSOUNDBUFFER b, uint64_t now)
{
    double elapsed = (double)(now - b->updated) / 1000000000.0;
    b->updated = now;
    if (!b->playing || b->paused || !b->size)
        return;
    b->position += elapsed * sound_byte_rate(&b->format);
    if (b->position >= b->size) {
        if (b->looping)
            b->position = fmod(b->position, b->size);
        else {
            b->position = b->size;
            b->playing = 0;
        }
    }
}

static HRESULT create_buffer(LPDIRECTSOUND sound, const DSBUFFERDESC *desc, LPDIRECTSOUNDBUFFER *out)
{
    if (!out)
        return E_FAIL;
    *out = NULL;
    if (!sound || !desc)
        return E_FAIL;
    LPDIRECTSOUNDBUFFER b = calloc(1, sizeof(*b));
    if (!b)
        return E_FAIL;
    if (desc->dwBufferBytes) {
        b->allocation = calloc(1, desc->dwBufferBytes);
        if (!b->allocation) {
            free(b);
            return E_FAIL;
        }
    }
    b->data = b->allocation;
    b->size = desc->dwBufferBytes;
    b->flags = desc->dwFlags;
    b->input_bin = desc->dwInputMixBin;
    sound_copy_format(&b->format, desc->lpwfxFormat);
    sound_set_bins(&b->voice, desc->lpMixBins);
    b->updated = sound_now();
    sound_lock();
    b->next = sound->buffers;
    sound->buffers = b;
    *out = b;
    sound_unlock();
    return S_OK;
}

/* function_21e4b0 creates submixes with zero bytes and no format. */
ENTRY(IDirectSound_CreateSoundBuffer, 16);
HRESULT WINAPI IDirectSound_CreateSoundBuffer(LPDIRECTSOUND sound, const DSBUFFERDESC *desc,
                                              LPDIRECTSOUNDBUFFER *out, void *outer)
{
    return create_buffer(sound, desc, out);
}

/* function_221490 creates a formatted empty buffer, then attaches its own sample memory. */
ENTRY(DirectSoundCreateBuffer, 8);
void WINAPI DirectSoundCreateBuffer(const DSBUFFERDESC *desc, LPDIRECTSOUNDBUFFER *out)
{
    create_buffer(&sound_device, desc, out);
}

/* function_221490 supplies a 1000-byte pool allocation which the game owns.
   Locks on that buffer must address this very allocation. */
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
void WINAPI IDirectSoundBuffer_SetBufferData(LPDIRECTSOUNDBUFFER b, void *data, DWORD size)
{
    if (!b || (!data && size))
        return;
    sound_lock();
    b->data = data;
    b->size = size;
    if (!size && !is_mix_input(b))
        b->playing = 0;
    b->position = 0;
    b->updated = sound_now();
    sound_unlock();
}

/* function_21f720 writes every returned byte and omits both wrap outputs.
   The two ranges point into the same allocation for its entire lifetime. */
ENTRY(IDirectSoundBuffer_Lock, 32);
void WINAPI IDirectSoundBuffer_Lock(LPDIRECTSOUNDBUFFER b, DWORD offset, DWORD count,
                                    void **first, DWORD *first_size, void **second, DWORD *second_size, DWORD flags)
{
    sound_lock();
    DWORD available = b && b->data && offset < b->size ? b->size - offset : 0;
    DWORD span = available < count ? available : count;
    DWORD wrap = available && count > span ? (count < b->size ? count : b->size) - span : 0;
    if (first) *first = span ? b->data + offset : NULL;
    if (first_size) *first_size = span;
    if (second) *second = wrap ? b->data : NULL;
    if (second_size) *second_size = wrap;
    sound_unlock();
}

/* function_221490 plays the impulse with flag 1. The driver's unformatted
   submixes carry a live signal with no finite sample data (function_21e4b0). */
ENTRY(IDirectSoundBuffer_Play, 16);
void WINAPI IDirectSoundBuffer_Play(LPDIRECTSOUNDBUFFER b, DWORD a, DWORD c, DWORD flags)
{
    sound_lock();
    sound_buffer_advance(b, sound_now());
    if (b->position >= b->size)
        b->position = 0;
    b->looping = (flags & 1) != 0;
    b->playing = b->size || is_mix_input(b);
    b->paused = 0;
    sound_unlock();
}

/* function_21fa80 stops a running submix at time zero and checks it again next frame. */
ENTRY(IDirectSoundBuffer_StopEx, 16);
void WINAPI IDirectSoundBuffer_StopEx(LPDIRECTSOUNDBUFFER b, __int64 time, DWORD flags)
{
    sound_lock();
    sound_buffer_advance(b, sound_now());
    b->playing = b->paused = 0;
    sound_unlock();
}

/* function_21f570 and function_21f5a0 suspend and resume both impulse cursors. */
ENTRY(IDirectSoundBuffer_Pause, 8);
void WINAPI IDirectSoundBuffer_Pause(LPDIRECTSOUNDBUFFER b, DWORD pause)
{
    sound_lock();
    sound_buffer_advance(b, sound_now());
    b->paused = pause == DSBPAUSE_PAUSE;
    sound_unlock();
}

/* sound_voice_assign_channel and function_21fa80 use bit zero to choose a free voice. */
ENTRY(IDirectSoundBuffer_GetStatus, 8);
void WINAPI IDirectSoundBuffer_GetStatus(LPDIRECTSOUNDBUFFER b, DWORD *status)
{
    sound_lock();
    uint64_t now = sound_now();
    sound_buffer_advance(b, now);
    int playing = b->playing || ((b->flags & DSBCAPS_MIXIN) && sound_stream_feeds_buffer(b, now));
    *status = playing && !b->paused ? DSBSTATUS_PLAYING : 0;
    sound_unlock();
}

/* function_21f720 seeks to byte zero after rewriting the impulse. */
ENTRY(IDirectSoundBuffer_SetCurrentPosition, 8);
void WINAPI IDirectSoundBuffer_SetCurrentPosition(LPDIRECTSOUNDBUFFER b, DWORD position)
{
    sound_lock();
    sound_buffer_advance(b, sound_now());
    b->position = position < b->size ? position : b->size;
    sound_unlock();
}

/* function_21fa80 compares the inline bin pairs with the next routing request. */
ENTRY(IDirectSoundBuffer_GetVoiceProperties, 8);
void WINAPI IDirectSoundBuffer_GetVoiceProperties(LPDIRECTSOUNDBUFFER b, DSVOICEPROPS *out)
{
    sound_voice_properties(&b->voice, out);
}

/* function_21fa80 and the effects processor set signed gains including -10000. */
ENTRY(IDirectSoundBuffer_SetVolume, 8);
void WINAPI IDirectSoundBuffer_SetVolume(LPDIRECTSOUNDBUFFER b, LONG volume)
{
    STORE(b->voice.volume, volume);
}

/* function_221490 sets headroom independently of the impulse volume. */
ENTRY(IDirectSoundBuffer_SetHeadroom, 8);
void WINAPI IDirectSoundBuffer_SetHeadroom(LPDIRECTSOUNDBUFFER b, DWORD headroom)
{
    STORE(b->voice.headroom, headroom);
}

/* function_2216f0 replaces the full list from temporary pairs on the stack. */
ENTRY(IDirectSoundBuffer_SetMixBins, 8);
void WINAPI IDirectSoundBuffer_SetMixBins(LPDIRECTSOUNDBUFFER b, const DSMIXBINS *bins)
{
    sound_set_bins(&b->voice, bins);
}

/* function_2216f0 can change just the levels of the existing routes. */
ENTRY(IDirectSoundBuffer_SetMixBinVolumes, 8);
void WINAPI IDirectSoundBuffer_SetMixBinVolumes(LPDIRECTSOUNDBUFFER b, const DSMIXBINS *bins)
{
    sound_set_levels(&b->voice, bins);
}

/* sound_driver_voice_environment_set builds the filter on its stack. */
ENTRY(IDirectSoundBuffer_SetFilter, 8);
void WINAPI IDirectSoundBuffer_SetFilter(LPDIRECTSOUNDBUFFER b, const DSFILTERDESC *filter)
{
    STORE(b->voice.filter, *filter);
}

/* sound_driver_voice_environment_set defers the obstruction and room levels. */
ENTRY(IDirectSoundBuffer_SetI3DL2Source, 12);
void WINAPI IDirectSoundBuffer_SetI3DL2Source(LPDIRECTSOUNDBUFFER b, const DSI3DL2BUFFER *source, DWORD apply)
{
    SPATIAL_WRITE(b, spatial, environment, *source, apply);
}

/* sound_driver_voice_update passes the source position in device axis order. */
ENTRY(IDirectSoundBuffer_SetPosition, 20);
void WINAPI IDirectSoundBuffer_SetPosition(LPDIRECTSOUNDBUFFER b, float x, float y, float z, DWORD apply)
{
    struct sound_vector value = {x, y, z};
    SPATIAL_WRITE(b, spatial, position, value, apply);
}

/* sound_driver_voice_create_buffer supplies the largest float as the far distance. */
ENTRY(IDirectSoundBuffer_SetMaxDistance, 12);
void WINAPI IDirectSoundBuffer_SetMaxDistance(LPDIRECTSOUNDBUFFER b, float value, DWORD apply)
{
    SPATIAL_WRITE(b, spatial, maximum, value, apply);
}

/* sound_driver_voice_create_buffer also sets the near distance independently. */
ENTRY(IDirectSoundBuffer_SetMinDistance, 12);
void WINAPI IDirectSoundBuffer_SetMinDistance(LPDIRECTSOUNDBUFFER b, float value, DWORD apply)
{
    SPATIAL_WRITE(b, spatial, minimum, value, apply);
}

/* sound_driver_voice_create_buffer disables rolloff on newly allocated voices. */
ENTRY(IDirectSoundBuffer_SetRolloffFactor, 12);
void WINAPI IDirectSoundBuffer_SetRolloffFactor(LPDIRECTSOUNDBUFFER b, float factor, DWORD apply)
{
    SPATIAL_WRITE(b, spatial, rolloff, factor, apply);
}

/* sound_driver_voice_create_buffer disables source Doppler separately from the listener. */
ENTRY(IDirectSoundBuffer_SetDopplerFactor, 12);
void WINAPI IDirectSoundBuffer_SetDopplerFactor(LPDIRECTSOUNDBUFFER b, float factor, DWORD apply)
{
    SPATIAL_WRITE(b, spatial, doppler, factor, apply);
}

/* sound_driver_voice_create_buffer defers the signed level outside the cone. */
ENTRY(IDirectSoundBuffer_SetConeOutsideVolume, 12);
void WINAPI IDirectSoundBuffer_SetConeOutsideVolume(LPDIRECTSOUNDBUFFER b, LONG volume, DWORD apply)
{
    SPATIAL_WRITE(b, spatial, cone_volume, volume, apply);
}

/* function_21eae0 drops its references. Pool-backed sample memory belongs to the game. */
ENTRY(IDirectSoundBuffer_Release, 4);
void WINAPI IDirectSoundBuffer_Release(LPDIRECTSOUNDBUFFER b)
{
    sound_lock();
    LPDIRECTSOUNDBUFFER *link = &sound_device.buffers;
    while (*link && *link != b)
        link = &(*link)->next;
    if (*link) {
        *link = b->next;
        for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next)
            if (s->output == b)
                s->output = NULL;
        free(b->allocation);
        free(b);
    }
    sound_unlock();
}
