/* What the device's files share (state.h): its one lock, its clock, the copy of a format, and a voice's
   bins, levels and volume. */
#define _GNU_SOURCE
#include "state.h"
#include "waits.h"
#include <pthread.h>
#include "../runtime/monotonic.h"

/* The device's one lock. It is recursive: the game's callback for a completed packet runs while the lock
   is held, and it can submit another packet at once. */
static pthread_mutex_t mutex = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;

void sound_lock_without_mixing(void)
{
    pthread_mutex_lock(&mutex);
}

void sound_lock_and_mix(void)
{
    sound_lock_without_mixing();
    sound_mix_update(0);
}

void sound_lock_and_mix_if_step_due(void)
{
    sound_lock_without_mixing();
    sound_mix_if_step_due();
}

/* The game's work call (DirectSoundDoWork). Mixes what is due and delivers the callbacks of completed
   packets, which the 1 asks for. sound_lock_and_mix passes 0 and leaves them waiting.
   sound_waits_here records this thread as the game's thread unless the clock thread
   makes the work call during a game wait (waits.h). */
void sound_pump(void)
{
    sound_waits_here();
    sound_lock_without_mixing();
    sound_mix_update(1);
    sound_unlock();
}

void sound_unlock(void)
{
    pthread_mutex_unlock(&mutex);
}

/* Stops the mixer and closes the output as the process exits. Only the frames already rendered count,
   since the game's sample memory may be gone by now. The lock lets a thread that is mixing finish first. */
void sound_close_at_exit(void)
{
    pthread_mutex_lock(&mutex);
    sound_mix_stop();
    pthread_mutex_unlock(&mutex);
}

uint64_t sound_now(void)
{
    return port_monotonic_ns();
}

/* Copies the game's format to OUT, which is all zero if WAVE is NULL. The samples per block are read for
   a compressed format alone, since sound_driver_get_stream_format places that extra word only there. */
void sound_copy_format(struct sound_format *out, const WAVEFORMATEX *wave)
{
    memset(out, 0, sizeof(*out));
    if (!wave)
        return;
    out->wave = *wave;
    if (wave->wFormatTag == WAVE_FORMAT_XBOX_ADPCM && wave->cbSize >= sizeof(WORD))
        memcpy(&out->samples_per_block, (const BYTE *)wave + sizeof(*wave), sizeof(WORD));
}

/* Convert all stored volumes, including the unused slots, so replacing a list leaves no stale gains. */
static void update_route_gains(struct voice_settings *voice)
{
    for (unsigned i = 0; i < glide_routes; ++i)
        voice->levels[i] = sound_level(voice->pairs[i].lVolume);
}

/* Replaces the voice's routes and copies up to eight bin and volume
   pairs. A null list clears the routing flag. An empty list keeps
   the flag set with no routes. The game compares the count and the
   listed pairs in order. */
void sound_set_bins(struct voice_settings *voice, const DSMIXBINS *bins)
{
    sound_lock_and_mix_if_step_due();
    voice->routed = bins != NULL;
    voice->count = bins && PORT_LOAD(DSMIXBINVOLUMEPAIR *, bins->lpMixBinVolumePairs) ? bins->dwMixBinCount : 0;
    if (voice->count > glide_routes)
        voice->count = glide_routes;
    memset(voice->pairs, 0, sizeof(voice->pairs));
    if (voice->count)
        memcpy(voice->pairs, PORT_LOAD(DSMIXBINVOLUMEPAIR *, bins->lpMixBinVolumePairs), voice->count * sizeof(voice->pairs[0]));
    update_route_gains(voice);
    sound_unlock();
}

/* Updates every route whose bin matches a supplied volume. The game
   sends one volume per distinct bin, so repeated routes get the same
   volume. The identity and order of the routes stay intact. */
void sound_set_levels(struct voice_settings *voice, const DSMIXBINS *bins)
{
    sound_lock_and_mix_if_step_due();
    if (bins && PORT_LOAD(DSMIXBINVOLUMEPAIR *, bins->lpMixBinVolumePairs)) {
        for (DWORD i = 0; i < bins->dwMixBinCount; ++i) {
            const DSMIXBINVOLUMEPAIR *pair = &PORT_LOAD(DSMIXBINVOLUMEPAIR *, bins->lpMixBinVolumePairs)[i];
            for (DWORD j = 0; j < voice->count; ++j)
                if (voice->pairs[j].dwMixBin == pair->dwMixBin)
                    voice->pairs[j].lVolume = pair->lVolume;
        }
        update_route_gains(voice);
    }
    sound_unlock();
}

/* Stores the voice's volume and the gain it represents (state.h).
   A new voice has zero in both fields. At zero volume, routing.c starts
   with a gain of 1 and still accounts for headroom. */
void sound_set_volume(struct voice_settings *voice, LONG volume)
{
    sound_lock_without_mixing();
    if (voice->volume != volume) {
        sound_mix_if_step_due();
        voice->volume = volume;
        voice->gain = sound_level(volume);
    }
    sound_unlock();
}

/* Writes the route count followed by its bin and volume pairs.
   The rest of the record is zero. sound_driver_channel_update reads
   the count and pairs directly from this 0x5c-byte record. */
void sound_voice_properties(const struct voice_settings *voice, DSVOICEPROPS *properties)
{
    sound_lock_and_mix_if_step_due();
    memset(properties, 0, sizeof(*properties));
    properties->dwMixBinCount = voice->count;
    memcpy(properties->aMixBinVolumePairs, voice->pairs, voice->count * sizeof(voice->pairs[0]));
    sound_unlock();
}
