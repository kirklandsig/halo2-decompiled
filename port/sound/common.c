/* Host clock, serialization and the formats and mix lists shared by voices. */
#define _GNU_SOURCE
#include "state.h"
#include <pthread.h>
#include <time.h>

/* A completion can immediately submit another packet through the game. */
static pthread_mutex_t mutex = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;

void sound_lock(void)
{
    pthread_mutex_lock(&mutex);
}

void sound_unlock(void)
{
    pthread_mutex_unlock(&mutex);
}

uint64_t sound_now(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (uint64_t)time.tv_sec * 1000000000 + time.tv_nsec;
}

/* function_21e410 places the extra word only after a compressed format. */
void sound_copy_format(struct sound_format *out, const WAVEFORMATEX *wave)
{
    if (!wave)
        return;
    out->wave = *wave;
    if (wave->wFormatTag == WAVE_FORMAT_XBOX_ADPCM && wave->cbSize >= sizeof(WORD))
        memcpy(&out->samples_per_block, (const BYTE *)wave + sizeof(*wave), sizeof(WORD));
}

double sound_byte_rate(const struct sound_format *format)
{
    const WAVEFORMATEX *wave = &format->wave;
    if (format->samples_per_block)
        return (double)wave->nSamplesPerSec * wave->nBlockAlign / format->samples_per_block;
    if (wave->nAvgBytesPerSec)
        return wave->nAvgBytesPerSec;
    return (double)wave->nSamplesPerSec * wave->nBlockAlign;
}

/* function_2216f0 compares the order and all eight possible pairs. */
void sound_set_bins(struct voice_settings *voice, const DSMIXBINS *bins)
{
    sound_lock();
    voice->count = bins && bins->lpMixBinVolumePairs ? bins->dwMixBinCount : 0;
    if (voice->count > 8)
        voice->count = 8;
    memset(voice->pairs, 0, sizeof(voice->pairs));
    if (voice->count)
        memcpy(voice->pairs, bins->lpMixBinVolumePairs, voice->count * sizeof(voice->pairs[0]));
    sound_unlock();
}

/* function_2215d0 sends one volume per distinct bin, including repeats in
   the original routing. The identity and order of the routes stay intact. */
void sound_set_levels(struct voice_settings *voice, const DSMIXBINS *bins)
{
    sound_lock();
    if (bins && bins->lpMixBinVolumePairs) {
        for (DWORD i = 0; i < bins->dwMixBinCount; ++i) {
            const DSMIXBINVOLUMEPAIR *pair = &bins->lpMixBinVolumePairs[i];
            for (DWORD j = 0; j < voice->count; ++j)
                if (voice->pairs[j].dwMixBin == pair->dwMixBin)
                    voice->pairs[j].lVolume = pair->lVolume;
        }
    }
    sound_unlock();
}

/* function_21fa80 reads an inline count and pairs in a 0x5c byte record. */
void sound_voice_properties(const struct voice_settings *voice, DSVOICEPROPS *properties)
{
    sound_lock();
    memset(properties, 0, sizeof(*properties));
    properties->port_unknown00[0] = voice->count;
    memcpy(&properties->port_unknown00[1], voice->pairs, voice->count * sizeof(voice->pairs[0]));
    sound_unlock();
}
