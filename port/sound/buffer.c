/* Manages sound buffers, their playback cursors and their source settings.
   A buffer can own its samples, use the caller's memory or take sound
   from other voices. Start at create_buffer for setup and sound_buffer_mix
   for sample playback. bus.c mixes the inputs from other voices. */
#include "state.h"
#include <stdlib.h>

/* The one flag of a play that the game sets: from the end back to the start. */
enum { play_looping = 1 };

/* Other voices can play into a mix input. It can play without samples of its own. */
static int is_mix_input(LPDIRECTSOUNDBUFFER b)
{
    return (b->flags & (DSBCAPS_MIXIN | DSBCAPS_FXIN | DSBCAPS_FXIN2)) != 0;
}

/* What plays next is a new sound: its filters start clear, and it has its own
   place among the speakers from its first frame, with no glide from the last
   sound's (routing.c). */
static inline __attribute__((always_inline)) void forget_last_sound(LPDIRECTSOUNDBUFFER b)
{
    b->source_tail = 0;
    memset(&b->filter, 0, sizeof(b->filter));
    memset(b->bands, 0, sizeof(b->bands));
    b->glide.known = 0;
}

/* Plays the buffer's own samples into MIX for the next FRAMES. With MIX NULL nobody hears
   them, and only the time passes. After the last sample, keep mixing until
   the filters and the ears have fallen silent (source_tail). */
void sound_buffer_mix(LPDIRECTSOUNDBUFFER b, struct sound_mix *mix, unsigned frames)
{
    if ((!b->playing && !b->source_tail) || b->paused || !b->samples.frames || !frames)
        return;
    if (!mix && !b->playing) {
        b->source_tail = 0;
        return;
    }
    uint64_t end = b->samples.frames * frame_unit;
    /* The game keeps impulse loops playing at silence. Until the first
       audible send there is no gain to glide from (sound_route_paths).
       Filters and wall losses still need their history, even in silence. */
    if (b->looping && (!mix || (b->voice.volume <= sound_silent && !b->glide.known &&
                                !b->voice.filter.dwMode && !b->spatial.environment_set))) {
        b->player.phase = (b->player.phase + frames * b->player.step) % end;
        return;
    }
    struct sound_pair samples[sound_block_frames];
    unsigned count = 0;
    if (b->playing) {
        if (b->looping && b->player.phase == end) /* a seek to the end */
            b->player.phase = 0;
        count = sound_mix_span(&b->format, &b->player, &b->samples, b->looping ? &b->samples : NULL,
                               mix ? samples : NULL, frames);
        if (b->player.phase >= end) {
            if (b->looping)
                b->player.phase %= end;
            else {
                b->player.phase = end;
                b->playing = 0;
            }
        }
    }
    if (mix) {
        if (count < frames && (b->voice.filter.dwMode || b->spatial.environment_set)) {
            memset(samples + count, 0, (frames - count) * sizeof(*samples));
            count = frames;
        }
        unsigned channels = b->format.wave.nChannels;
        sound_filter_apply(&b->filter, &b->voice.filter, channels, 0, samples, count);
        sound_route(mix, &b->voice, channels, b, samples, count);
        b->source_tail = !b->playing && (sound_filter_tail(&b->filter) || sound_environment_tail(b->bands) ||
                                         b->ears.tail);
    }
}

static HRESULT create_buffer(LPDIRECTSOUND sound, const DSBUFFERDESC *desc, PORT_ADDRESS(LPDIRECTSOUNDBUFFER) *out)
{
    if (!out)
        return E_FAIL;
    *out = PORT_STORE(NULL);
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
    b->flags = desc->dwFlags;
    if (!(b->flags & DSBCAPS_CTRL3D) && !is_mix_input(b))
        b->voice.headroom = 600; /* a plain buffer starts 6 dB down */
    b->input_bin = desc->dwInputMixBin;
    sound_copy_format(&b->format, PORT_LOAD(LPWAVEFORMATEX, desc->lpwfxFormat));
    b->samples = sound_span(&b->format, b->allocation, desc->dwBufferBytes);
    b->player.step = sound_rate(sound_format_pitch(&b->format));
    sound_set_bins(&b->voice, PORT_LOAD(DSMIXBINS *, desc->lpMixBins));
    sound_lock_and_mix();
    sound_mix_start();
    b->next = sound->buffers;
    sound->buffers = b;
    *out = PORT_STORE(b);
    sound_unlock();
    return S_OK;
}

/* Creates a buffer and returns it through OUT. Returns S_OK, or E_FAIL with OUT null if it is supplied.
   sound_driver_initialize creates submixes with zero bytes and no format. */
ENTRY(IDirectSound_CreateSoundBuffer, 16);
HRESULT WINAPI IDirectSound_CreateSoundBuffer(LPDIRECTSOUND sound, const DSBUFFERDESC *desc,
                                              PORT_ADDRESS(LPDIRECTSOUNDBUFFER) *out, void *outer)
{
    return create_buffer(sound, desc, out);
}

/* Creates a buffer on the one sound device. OUT is null if that fails.
   sound_driver_create_impulse_buffer creates a formatted empty buffer, then attaches its own sample memory. */
ENTRY(DirectSoundCreateBuffer, 8);
void WINAPI DirectSoundCreateBuffer(const DSBUFFERDESC *desc, PORT_ADDRESS(LPDIRECTSOUNDBUFFER) *out)
{
    create_buffer(&sound_device, desc, out);
}

/* Attaches the caller's sample memory to the buffer and resets the playback cursor.
   NULL with size zero detaches the memory without restoring the buffer's own storage.
   sound_driver_create_impulse_buffer supplies a 1000-byte pool allocation that
   the game owns. Locks on that buffer must address this very allocation. */
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
void WINAPI IDirectSoundBuffer_SetBufferData(LPDIRECTSOUNDBUFFER b, void *data, DWORD size)
{
    if (!b || (!data && size))
        return;
    sound_lock_and_mix();
    b->samples = sound_span(&b->format, data, size);
    if (!b->samples.frames && !is_mix_input(b))
        b->playing = 0;
    b->player.phase = 0;
    b->player.block.data = NULL;
    forget_last_sound(b);
    sound_unlock();
}

/* Returns a writable range at the requested byte offset. If the range
   wraps, the second part starts at the beginning of the buffer.
   Both parts point into the current allocation. No lock stays held.
   sound_driver_trigger_impulse writes every returned byte and omits
   both outputs for the second part. */
ENTRY(IDirectSoundBuffer_Lock, 32);
void WINAPI IDirectSoundBuffer_Lock(LPDIRECTSOUNDBUFFER b, DWORD offset, DWORD count,
                                    PORT_ADDRESS(void *) *first, DWORD *first_size, PORT_ADDRESS(void *) *second, DWORD *second_size, DWORD flags)
{
    sound_lock_and_mix();
    DWORD size = b ? b->samples.bytes : 0;
    BYTE *data = b ? (BYTE *)b->samples.data : NULL;
    DWORD span = 0, wrap = 0;
    if (data && offset < size) {
        if (count > size)
            count = size;
        span = count < size - offset ? count : size - offset;
        wrap = count - span;
    }
    if (span) b->player.block.data = NULL;
    if (first) *first = PORT_STORE(span ? data + offset : NULL);
    if (first_size) *first_size = span;
    if (second) *second = PORT_STORE(wrap ? data : NULL);
    if (second_size) *second_size = wrap;
    sound_unlock();
}

/* Starts or resumes playback if the buffer has samples or takes input from
   other voices. A cursor at the end returns to the start.
   sound_driver_create_impulse_buffer sets flag 1 to repeat the impulse.
   The unformatted submixes that sound_driver_initialize creates carry a
   live signal with no finite sample data. */
ENTRY(IDirectSoundBuffer_Play, 16);
void WINAPI IDirectSoundBuffer_Play(LPDIRECTSOUNDBUFFER b, DWORD unused0, DWORD unused1, DWORD flags)
{
    sound_lock_and_mix();
    if (b->player.phase >= b->samples.frames * frame_unit)
        b->player.phase = 0;
    if (!b->playing)
        forget_last_sound(b);
    b->looping = (flags & play_looping) != 0;
    b->playing = b->samples.frames || is_mix_input(b);
    b->paused = 0;
    sound_unlock();
}

/* Clears the filter history for the buffer's own samples and both paths of its input mix. */
static void clear_buffer_filters(LPDIRECTSOUNDBUFFER b)
{
    memset(&b->filter, 0, sizeof(b->filter));
    memset(&b->bus.direct_filter, 0, sizeof(b->bus.direct_filter));
    memset(&b->bus.room_filter, 0, sizeof(b->bus.room_filter));
}

/* Stops playback immediately and clears the filter history on the buffer
   and its inputs. The time and flags have no effect.
   sound_driver_channel_update requests a stop at time zero for a running submix. */
ENTRY(IDirectSoundBuffer_StopEx, 16);
void WINAPI IDirectSoundBuffer_StopEx(LPDIRECTSOUNDBUFFER b, __int64 time, DWORD flags)
{
    sound_lock_and_mix();
    b->playing = b->paused = 0;
    b->source_tail = b->bus.tail = 0;
    clear_buffer_filters(b);
    memset(b->bus.bands, 0, sizeof(b->bus.bands));
    memset(b->bands, 0, sizeof(b->bands));
    /* A stream can keep feeding this buffer without another Play. */
    memset(&b->ears, 0, sizeof(b->ears));
    b->glide.known = 0;
    sound_unlock();
}

/* Holds the playback cursor with DSBPAUSE_PAUSE and lets it go on with any other value.
   sound_driver_pause_impulses and sound_driver_resume_impulses do this to both impulse buffers. */
ENTRY(IDirectSoundBuffer_Pause, 8);
void WINAPI IDirectSoundBuffer_Pause(LPDIRECTSOUNDBUFFER b, DWORD pause)
{
    sound_lock_and_mix();
    b->paused = pause == DSBPAUSE_PAUSE;
    sound_unlock();
}

/* Reports bit zero as set when the buffer is playing and is not paused.
   A MIXIN buffer also counts as playing while an unpaused stream with
   packets has it as its output buffer, even if its bins route the sound
   elsewhere. Pausing the buffer clears the reported bit either way.
   sound_voice_assign_channel checks this bit when a sound requests a particular buffer.
   sound_driver_channel_update checks it before starting or stopping a submix. */
ENTRY(IDirectSoundBuffer_GetStatus, 8);
void WINAPI IDirectSoundBuffer_GetStatus(LPDIRECTSOUNDBUFFER b, DWORD *status)
{
    b = PORT_MAC_OBJECT(b);
    sound_lock_and_mix_if_step_due();
    int playing = b->playing || ((b->flags & DSBCAPS_MIXIN) && sound_stream_feeds_buffer(b));
    *status = playing && !b->paused ? DSBSTATUS_PLAYING : 0;
    sound_unlock();
}

/* Moves the playback cursor to the requested byte position or the end
   of the buffer, whichever comes first. Clears the previous sound's
   filter history and resets the gains so the next sound starts without a glide.
   It does not start playback.
   sound_driver_trigger_impulse seeks to byte zero after rewriting
   the impulse so the new sound starts there. */
ENTRY(IDirectSoundBuffer_SetCurrentPosition, 8);
void WINAPI IDirectSoundBuffer_SetCurrentPosition(LPDIRECTSOUNDBUFFER b, DWORD position)
{
    sound_lock_and_mix();
    uint64_t end = b->samples.frames * frame_unit;
    uint64_t phase = position < b->samples.bytes ? sound_seek(&b->format, position) : end;
    b->player.phase = phase < end ? phase : end;
    forget_last_sound(b);
    sound_unlock();
}

/* Writes the number of routes and their bin and volume pairs into the
   output record. The rest of the record is zero.
   sound_driver_channel_update reads both buffers but compares only
   the submix's routes with the next routing request. */
ENTRY(IDirectSoundBuffer_GetVoiceProperties, 8);
void WINAPI IDirectSoundBuffer_GetVoiceProperties(LPDIRECTSOUNDBUFFER b, DSVOICEPROPS *out)
{
    sound_voice_properties(&b->voice, out);
}

/* Sets the buffer's own volume in hundredths of a decibel. At -6400 and below the target gain is zero.
   With glides enabled, the sound can fade to silence.
   sound_driver_channel_update silences a buffer with -10000, the effects processor with -6400. */
ENTRY(IDirectSoundBuffer_SetVolume, 8);
void WINAPI IDirectSoundBuffer_SetVolume(LPDIRECTSOUNDBUFFER b, LONG volume)
{
    sound_set_volume(&b->voice, volume);
}

/* Headroom in hundredths of a decibel. sound_driver_create_impulse_buffer sets it to zero. */
ENTRY(IDirectSoundBuffer_SetHeadroom, 8);
void WINAPI IDirectSoundBuffer_SetHeadroom(LPDIRECTSOUNDBUFFER b, DWORD headroom)
{
    STORE(b->voice.headroom, headroom);
}

/* Replaces the buffer's list with up to eight bin and volume pairs from BINS.
   The game passes temporary pairs on the stack. */
ENTRY(IDirectSoundBuffer_SetMixBins, 8);
void WINAPI IDirectSoundBuffer_SetMixBins(LPDIRECTSOUNDBUFFER b, const DSMIXBINS *bins)
{
    sound_set_bins(&b->voice, bins);
}

/* Changes the volumes of bins that are already in the list. The list itself stays as it is. */
ENTRY(IDirectSoundBuffer_SetMixBinVolumes, 8);
void WINAPI IDirectSoundBuffer_SetMixBinVolumes(LPDIRECTSOUNDBUFFER b, const DSMIXBINS *bins)
{
    sound_set_levels(&b->voice, bins);
}

/* Copies the filter settings and clears the filter history if the mode changes.
   sound_driver_voice_environment_set builds the filter on its stack. */
ENTRY(IDirectSoundBuffer_SetFilter, 8);
void WINAPI IDirectSoundBuffer_SetFilter(LPDIRECTSOUNDBUFFER b, const DSFILTERDESC *filter)
{
    sound_lock_without_mixing();
    if (memcmp(&b->voice.filter, filter, sizeof(*filter))) {
        sound_mix_if_step_due();
        if (filter->dwMode != b->voice.filter.dwMode)
            clear_buffer_filters(b);
        b->voice.filter = *filter;
    }
    sound_unlock();
}

/* Saves the source environment and computes its direct and room levels. */
static void set_source_environment(struct source_settings *settings, const DSI3DL2BUFFER *source)
{
    settings->environment = *source;
    settings->environment_set = 1;
    sound_room_levels(settings);
}

/* Saves the source environment for the next commit. DS3D_IMMEDIATE
   also applies it to the current sound.
   sound_driver_voice_environment_set defers the obstruction and room levels. */
ENTRY(IDirectSoundBuffer_SetI3DL2Source, 12);
void WINAPI IDirectSoundBuffer_SetI3DL2Source(LPDIRECTSOUNDBUFFER b, const DSI3DL2BUFFER *source, DWORD apply)
{
    sound_lock_without_mixing();
    set_source_environment(&b->staged, source);
    if (apply == DS3D_IMMEDIATE) {
        sound_mix_if_step_due();
        set_source_environment(&b->spatial, source);
    }
    sound_unlock();
}

/* Sets where the source stands, at once or at the next commit.
   sound_driver_voice_update passes the position in the device's axis order, with Y for height. */
ENTRY(IDirectSoundBuffer_SetPosition, 20);
void WINAPI IDirectSoundBuffer_SetPosition(LPDIRECTSOUNDBUFFER b, float x, float y, float z, DWORD apply)
{
    struct sound_vector value = {x, y, z};
    SPATIAL_WRITE(b, spatial, position, value, apply);
}

/* With positive rolloff, a positive far distance silences the source
   at or beyond it once past the near distance.
   sound_driver_voice_create_buffer supplies the largest float. */
ENTRY(IDirectSoundBuffer_SetMaxDistance, 12);
void WINAPI IDirectSoundBuffer_SetMaxDistance(LPDIRECTSOUNDBUFFER b, float value, DWORD apply)
{
    SPATIAL_WRITE(b, spatial, maximum, value, apply);
}

/* Sets the near distance, up to which distance takes nothing from the source's level.
   sound_driver_voice_create_buffer supplies the largest float here too. */
ENTRY(IDirectSoundBuffer_SetMinDistance, 12);
void WINAPI IDirectSoundBuffer_SetMinDistance(LPDIRECTSOUNDBUFFER b, float value, DWORD apply)
{
    SPATIAL_WRITE(b, spatial, minimum, value, apply);
}

/* Sets the source's own rolloff factor, which takes precedence over
   the listener's factor. The change takes effect at the next commit
   or at once with DS3D_IMMEDIATE.
   sound_driver_voice_create_buffer disables rolloff on new voices. */
ENTRY(IDirectSoundBuffer_SetRolloffFactor, 12);
void WINAPI IDirectSoundBuffer_SetRolloffFactor(LPDIRECTSOUNDBUFFER b, float factor, DWORD apply)
{
    sound_lock_without_mixing();
    b->staged.rolloff = factor;
    b->staged.own_rolloff = 1;
    if (apply == DS3D_IMMEDIATE) {
        sound_mix_if_step_due();
        b->spatial.rolloff = factor;
        b->spatial.own_rolloff = 1;
    }
    sound_unlock();
}

/* Stores the source's Doppler factor. The mixer does not use it: the game works out the shift itself.
   sound_driver_voice_create_buffer disables source Doppler separately from the listener. */
ENTRY(IDirectSoundBuffer_SetDopplerFactor, 12);
void WINAPI IDirectSoundBuffer_SetDopplerFactor(LPDIRECTSOUNDBUFFER b, float factor, DWORD apply)
{
    SPATIAL_WRITE(b, spatial, doppler, factor, apply);
}

/* Stores the source's level outside its cone. The mixer does not use it: the game works out the cone itself.
   sound_driver_voice_create_buffer defers the signed level. */
ENTRY(IDirectSoundBuffer_SetConeOutsideVolume, 12);
void WINAPI IDirectSoundBuffer_SetConeOutsideVolume(LPDIRECTSOUNDBUFFER b, LONG volume, DWORD apply)
{
    SPATIAL_WRITE(b, spatial, cone_volume, volume, apply);
}

/* Removes the buffer from the device, disconnects streams that feed it
   and frees the buffer and its own allocation. Pool-backed sample memory
   belongs to the game. sound_driver_dispose drops its references here. */
ENTRY(IDirectSoundBuffer_Release, 4);
void WINAPI IDirectSoundBuffer_Release(LPDIRECTSOUNDBUFFER b)
{
    b = PORT_MAC_OBJECT(b);
    sound_lock_and_mix();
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
        if (!sound_device.references && !sound_device.buffers && !sound_device.streams)
            sound_mix_stop();
    }
    sound_unlock();
}
