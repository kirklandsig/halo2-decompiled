/* Queues decoded speech and voice mail from the voice engine and mixes them
   into the device's output. Start at sound_voice_feed to see how samples
   enter a queue and at mix_talker to see how they play. start_when_ready
   sets the starting time and catch_up trims delays in live speech.
   Each talker is resampled and follows the same routes as a mono game
   sound (voice_source.h). */
#include "state.h"
#include "voice_source.h"
#include <stdlib.h>

/* Each queue holds one second. The game sends 20 ms blocks in batches
   about 83 ms apart. The first batch can hold just 60 ms. To cover delays,
   playback starts when the queue holds its lead or the first sample has
   waited that long. The initial lead of 120 ms covers one batch interval
   and one game frame.

   Running dry mid-word adds 20 ms to the next talk's lead, up to 400 ms.
   If speech arrives less than 500 ms from the start of the block
   that ran dry, use a 60 ms lead. A quiet ending cuts the lead by 20 ms,
   down to 120 ms.

   For live talkers, check the minimum queue depth about every six seconds.
   Count each mixer block in whole input samples plus one, including
   the whole block in which playback starts.
   Keep 80 ms to cover a lost batch, plus the extra lead for past breaks.
   Trim any excess from later pauses and reduce the extra lead by 20 ms.
   Above 600 ms, even speech can lose a block. Voice mail skips these cuts. */
enum {
    voice_samples_per_ms = sound_voice_rate / 1000,
    voice_capacity = sound_voice_rate,
    voice_block = 20 * voice_samples_per_ms,
    voice_lead_least = 120 * voice_samples_per_ms,
    voice_lead_most = 400 * voice_samples_per_ms,
    voice_again = 60 * voice_samples_per_ms,  /* the lead after a break */
    voice_break_window_frames = sound_output_rate / 2, /* the frames after which a talk is another */
    voice_change = 20 * voice_samples_per_ms, /* a longer or a shorter wait */
    /* In tests on a poor network, a two-second window doubles the silence.
       A 40 ms reserve makes the queue run dry up to twice as often. */
    voice_window = 6000 * voice_samples_per_ms,
    voice_spare = 80 * voice_samples_per_ms,
    voice_too_late = 600 * voice_samples_per_ms,
    voice_speech_cut_interval = 4 * voice_block, /* about 80 ms after a cut during speech */
    voice_join = 5 * voice_samples_per_ms,  /* two pieces run into one another over this */
    voice_tail = 10 * voice_samples_per_ms, /* what a word that breaks off fades over */
    output_frames_per_voice_sample = sound_output_rate / sound_voice_rate,
    voice_silent = -10000 /* the game's least volume (voice_observer_compute_mix_bins) */
};

/* Speech must clear the noise floor and exceed a quarter of the recent peak.
   Each block, even a final partial one, reduces the old peak by a
   fiftieth rounded down before comparing it with the new level. */
enum { noise_floor = 60, speech_peak_divisor = 4, peak_decay_divisor = 50 };

struct talker {
    int on, playing, broken;   /* enabled, playing, last word cut short */
    unsigned first, held;      /* index of the oldest sample and number of queued samples */
    unsigned extra_lead_samples;
    unsigned peak;             /* decaying peak of the blocks' mean absolute sample values */
    unsigned window, least;    /* elapsed samples and minimum queue depth in this window */
    unsigned late;             /* samples to be left out of its pauses */
    unsigned next_cut;         /* samples until a block may be left out again */
    unsigned tail_left;        /* frames of TAIL still to play */
    uint64_t phase;            /* from the oldest held sample, in frame_unit a sample */
    uint64_t waited_from;      /* the device's frame when the first sample that waits came */
    uint64_t dry_at;           /* first device frame of the block in which the queue ran dry */
    struct voice_settings voice;
    struct sound_glide glide;
    int16_t samples[voice_capacity], tail[voice_tail];
};

/* The voice mail talkers start on (voice_source.h). */
static struct talker talkers[sound_voice_talkers] = {
    [sound_voice_mail] = {.on = 1},
    [sound_voice_mail + 1] = {.on = 1},
    [sound_voice_mail + 2] = {.on = 1},
    [sound_voice_mail + 3] = {.on = 1},
};

/* Phase advance per output frame. One input sample spans frame_unit
   units of phase, or output_frames_per_voice_sample output frames. */
static const uint64_t step = (uint64_t)sound_voice_rate * rate_scale;

static int sample(const struct talker *t, uint64_t index)
{
    return t->samples[(t->first + (unsigned)index) % voice_capacity];
}

/* The oldest samples give way (under the lock); a playing talker goes on
   from the sample that is now its oldest, at the same fraction. */
static void drop_oldest(struct talker *t, unsigned count)
{
    uint64_t gone = (uint64_t)count * frame_unit;
    t->first = (t->first + count) % voice_capacity;
    t->held -= count;
    t->phase = t->phase >= gone ? t->phase - gone : t->phase % frame_unit;
}

/* The mean size of the COUNT samples from INDEX on. */
static unsigned loudness(const struct talker *t, unsigned index, unsigned count)
{
    unsigned sum = 0;
    for (unsigned i = 0; i < count; ++i)
        sum += (unsigned)abs(sample(t, index + i));
    return count ? sum / count : 0;
}

/* Whether a block this loud is speech and no pause in it: within 12 dB of
   how loud the talk gets, and more than the hiss of a room. */
static int spoken(const struct talker *t, unsigned level)
{
    return level > noise_floor && level * speech_peak_divisor > t->peak;
}

/* Subtracts samples from a queue count without wrapping below zero. */
static inline __attribute__((always_inline)) unsigned subtract_to_zero(unsigned count, unsigned samples)
{
    return count > samples ? count - samples : 0;
}

/* Lets a late talker catch up by skipping a block in a pause or, if very late,
   during speech. To avoid a click, it crossfades the start of the skipped
   block into the start of the following block. */
static void catch_up(struct talker *t, unsigned frames)
{
    unsigned spare = voice_spare + t->extra_lead_samples;
    unsigned passed = frames / output_frames_per_voice_sample + 1;
    t->window += passed;
    if (t->held < t->least)
        t->least = t->held;
    if (t->window >= voice_window) {
        t->late = subtract_to_zero(t->least, spare);
        t->window = 0;
        t->least = t->held;
        t->extra_lead_samples = subtract_to_zero(t->extra_lead_samples, voice_change);
    }
    unsigned at = (unsigned)(t->phase / frame_unit);
    t->next_cut = subtract_to_zero(t->next_cut, passed);
    if (t->next_cut || (t->late < voice_block && t->held <= voice_too_late) || t->held < at + voice_block + voice_spare)
        return;
    int quiet = !spoken(t, loudness(t, at, voice_block));
    if (!quiet && t->held <= voice_too_late)
        return;
    for (unsigned i = 0; i < voice_join; ++i) {
        int16_t *after = &t->samples[(t->first + at + voice_block + i) % voice_capacity];
        *after = (int16_t)(sample(t, at + i) + (*after - sample(t, at + i)) * (int)i / voice_join);
    }
    drop_oldest(t, voice_block);
    t->late = subtract_to_zero(t->late, voice_block);
    t->least = subtract_to_zero(t->least, voice_block);
    t->next_cut = quiet ? voice_join : voice_speech_cut_interval;
}

/* Ends a talk whose queue ran dry in the block that starts at NOW, and empties
   the queue. If the last 20 ms were speech, a word broke off. Then the next
   lead grows, and the last 10 ms go into TAIL to be played backwards as they
   fade, so that the sound neither stops at a step nor says anything new. After
   a quiet ending the next lead shrinks. The ring keeps samples that have been
   played, so the last 20 ms are there even if the queue held less. */
static void run_dry(struct talker *t, uint64_t now)
{
    t->broken = spoken(t, loudness(t, t->held + voice_capacity - voice_block, voice_block));
    if (t->broken) {
        t->extra_lead_samples += voice_change;
        if (t->extra_lead_samples > voice_lead_most - voice_lead_least)
            t->extra_lead_samples = voice_lead_most - voice_lead_least;
        for (unsigned i = 0; i < voice_tail; ++i)
            t->tail[i] = (int16_t)(sample(t, t->held + voice_capacity - 1 - i) *
                                   (int)(voice_tail - i) / (voice_tail + 1));
        t->tail_left = voice_tail * output_frames_per_voice_sample;
    } else {
        t->extra_lead_samples = subtract_to_zero(t->extra_lead_samples, voice_change);
    }
    t->playing = 0;
    t->dry_at = now;
    t->first = (t->first + t->held) % voice_capacity;
    t->held = 0;
    t->phase = 0;
}

/* Whether LIST names BIN, and where. */
static int listed(const DSMIXBINVOLUMEPAIR *list, DWORD count, DWORD bin, DWORD *at)
{
    for (DWORD i = 0; i < count; ++i)
        if (list[i].dwMixBin == bin) {
            *at = i;
            return 1;
        }
    return 0;
}

/* Sets a talker's routes, keeping bins in place because the mixer tracks levels by position (routing.c).
   As the game omits the quietest speaker, bins dropped from a playing talker's list fade out
   and new ones start at silence when the mixer glides between levels.
   Uses the supplied list directly if it repeats a bin or the combined list would be too long. */
void SOUND_VOICE_CALL sound_voice_route(unsigned talker, const struct port_dsmixbins *bins)
{
    if (talker >= sound_voice_talkers)
        return;
    sound_lock_and_mix();
    struct voice_settings *voice = &talkers[talker].voice;
    DSMIXBINVOLUMEPAIR pairs[glide_routes];
    const DSMIXBINVOLUMEPAIR *incoming = bins ? PORT_LOAD(DSMIXBINVOLUMEPAIR *, bins->lpMixBinVolumePairs) : NULL;
    DWORD used = 0, at, given = incoming ? bins->dwMixBinCount : 0;
    int fits = voice->routed && given > 0 && given <= glide_routes;
    for (DWORD i = 0; fits && i < voice->count; ++i) {
        pairs[used] = voice->pairs[i];
        pairs[used].lVolume = listed(incoming, given, pairs[used].dwMixBin, &at) ? incoming[at].lVolume : voice_silent;
        ++used;
    }
    for (DWORD i = 0; fits && i < given; ++i) {
        const DSMIXBINVOLUMEPAIR *pair = &incoming[i];
        if (listed(incoming, i, pair->dwMixBin, &at))
            fits = 0;
        else if (!listed(voice->pairs, voice->count, pair->dwMixBin, &at)) {
            if (used == glide_routes) {
                fits = 0;
            } else {
                sound_glide_joins(&talkers[talker].glide, used, pair->dwMixBin);
                pairs[used++] = *pair;
            }
        }
    }
    DSMIXBINS kept = {used, PORT_STORE(pairs)};
    sound_set_bins(voice, fits ? &kept : bins);
    sound_unlock();
}

void SOUND_VOICE_CALL sound_voice_enable(unsigned talker, int on)
{
    if (talker >= sound_voice_talkers)
        return;
    sound_lock_and_mix();
    struct talker *t = &talkers[talker];
    t->on = on != 0;
    if (!t->on) {
        t->held = t->tail_left = 0;
        t->playing = t->broken = 0;
        t->phase = 0;
    }
    sound_unlock();
}

void SOUND_VOICE_CALL sound_voice_feed(unsigned talker, const int16_t *samples, unsigned count)
{
    if (talker >= sound_voice_talkers || !samples || !count)
        return;
    /* Ask the mixer to render what is due before queuing these samples.
       During a callback the mixer stays at the callback's frame. */
    sound_lock_and_mix();
    struct talker *t = &talkers[talker];
    if (t->on) {
        if (count > voice_capacity) {
            drop_oldest(t, t->held);
            samples += count - voice_capacity;
            count = voice_capacity;
        } else if (t->held + count > voice_capacity) {
            drop_oldest(t, t->held + count - voice_capacity);
        }
        /* If the new talk is shorter than the history run_dry reads,
           pad its beginning with silence so the fade cannot repeat an older talk. */
        if (!t->held && count < voice_block)
            for (unsigned i = 1; i <= voice_block - count; ++i)
                t->samples[(t->first + voice_capacity - i) % voice_capacity] = 0;
        unsigned end = (t->first + t->held) % voice_capacity;
        unsigned part = voice_capacity - end < count ? voice_capacity - end : count;
        memcpy(t->samples + end, samples, part * sizeof(*samples));
        if (part < count)
            memcpy(t->samples, samples + part, (count - part) * sizeof(*samples));
        if (!t->held)
            t->waited_from = sound_device.frame;
        for (unsigned i = 0; i < count; i += voice_block) {
            unsigned here = count - i < voice_block ? count - i : voice_block, level = loudness(t, t->held + i, here);
            t->peak -= t->peak / peak_decay_divisor;
            if (level > t->peak)
                t->peak = level;
        }
        t->held += count;
    }
    sound_unlock();
}

unsigned SOUND_VOICE_CALL sound_voice_held(unsigned talker)
{
    if (talker >= sound_voice_talkers)
        return 0;
    sound_lock_and_mix();
    unsigned held = talkers[talker].held;
    sound_unlock();
    return held;
}

/* Estimates how many milliseconds of queued sound and startup wait remain.
   For half a second from the start of the block that ran dry mid-word,
   returns 0 until playback resumes, even with new samples waiting.
   After that, the estimate uses the normal startup lead. Playback can
   still use the shorter lead for samples that arrived in that window.
   Otherwise an empty queue gives -1. A disabled or invalid talker
   also gives -1. */
int SOUND_VOICE_CALL sound_voice_left(unsigned talker)
{
    if (talker >= sound_voice_talkers)
        return -1;
    sound_lock_and_mix();
    const struct talker *t = &talkers[talker];
    uint64_t now = sound_device.frame;
    int left = -1;
    if (t->on && t->broken && !t->playing && now - t->dry_at < voice_break_window_frames) {
        left = 0;
    } else if (t->on && t->held) {
        unsigned lead = voice_lead_least + t->extra_lead_samples;
        uint64_t starts = t->waited_from + (uint64_t)lead * output_frames_per_voice_sample;
        left = (int)(t->held / voice_samples_per_ms);
        if (!t->playing && t->held < lead && starts > now && t->waited_from <= now)
            left += (int)((starts - now) / (sound_output_rate / 1000));
    }
    sound_unlock();
    return left;
}

/* Adds what is left of a word that broke off, from frame FROM of the block
   on. Gives the frame after it. */
static unsigned mix_tail(struct talker *t, struct sound_pair *rendered, unsigned from, unsigned frames)
{
    unsigned count = frames - from < t->tail_left ? frames - from : t->tail_left;
    unsigned at = voice_tail * output_frames_per_voice_sample - t->tail_left;
    for (unsigned i = 0; i < count; ++i, ++at) {
        unsigned index = at / output_frames_per_voice_sample;
        int a = t->tail[index], b = index + 1 < voice_tail ? t->tail[index + 1] : 0;
        double value = a + (b - a) * (double)(at % output_frames_per_voice_sample) / output_frames_per_voice_sample;
        rendered[from + i].left += value;
        rendered[from + i].right += value;
    }
    t->tail_left -= count;
    return from + count;
}

/* Starts a waiting talker once it holds its lead, or once its first sample has
   waited that long. Gives the frame of this block at which it begins, or FRAMES
   if it goes on waiting. If its last talk broke off in the middle of a word, the
   first 5 ms of queued samples fade in, or as many as it holds. */
static unsigned start_when_ready(struct talker *t, uint64_t now, unsigned frames)
{
    unsigned from = 0, lead = voice_lead_least + t->extra_lead_samples;
    if (t->waited_from > now + frames)
        t->waited_from = now; /* the device's clock started again */
    if (t->broken && t->waited_from - t->dry_at < voice_break_window_frames)
        lead = voice_again;
    if (t->held < lead) {
        uint64_t due = t->waited_from + lead * output_frames_per_voice_sample;
        from = due >= now + frames ? frames : due > now ? (unsigned)(due - now) : 0;
    }
    if (from < frames) {
        t->playing = 1;
        t->phase = 0;
        t->next_cut = t->window = t->late = 0;
        t->least = t->held;
        for (unsigned i = 0; t->broken && i < voice_join && i < t->held; ++i) {
            int16_t *s = &t->samples[(t->first + i) % voice_capacity];
            *s = (int16_t)(*s * (int)i / voice_join);
        }
    }
    return from;
}

/* Adds what a playing talker holds, from frame FROM of the block on, and
   gives the frame after it. DRY: that was all it held. */
static unsigned mix_held(struct talker *t, struct sound_pair *rendered, unsigned from, unsigned frames, int *dry)
{
    /* frames until every held sample has played, as sound_mix_span counts
       them; the last sample is held until its end */
    uint64_t end = (uint64_t)t->held * frame_unit;
    uint64_t remaining = 1 + (end - t->phase - 1) / step;
    unsigned count = frames - from;
    *dry = remaining <= count;
    if (*dry)
        count = (unsigned)remaining;
    for (unsigned i = from; i < from + count; ++i, t->phase += step) {
        uint64_t index = t->phase / frame_unit;
        unsigned fraction = (unsigned)(t->phase % frame_unit);
        int a = sample(t, index), b = index + 1 < t->held ? sample(t, index + 1) : a;
        double value = a;
        if (fraction) {
            double share = (double)fraction / frame_unit;
            value += (b - a) * share;
        }
        rendered[i].left += value;
        rendered[i].right += value;
    }
    return from + count;
}

/* Mixes one talker for the block that starts at frame NOW.
   First add any fade left from a broken word. Speech can resume before
   that fade ends, so add the queued samples to the same block. If they
   run out mid-word, start another fade in any frames left over.

   Route the result as a mono game voice with no 3D settings and no input
   buffer of its own. Its bins lead to the speakers, the rooms' shared
   send or the input buffers that receive them. Its levels glide as a
   game voice's do. After a gap in routing, a new talk starts at its own levels. */
static void mix_talker(struct talker *t, struct sound_mix *mix, uint64_t now, unsigned frames)
{
    struct sound_pair rendered[sound_block_frames];
    memset(rendered, 0, frames * sizeof(*rendered));
    unsigned from = 0, used = mix_tail(t, rendered, 0, frames);
    if (t->held && !t->playing)
        from = start_when_ready(t, now, frames);
    if (t->playing) {
        /* Voice mail skips the cuts used to catch up with live speech. */
        if (t < &talkers[sound_voice_mail])
            catch_up(t, frames);
        int dry;
        unsigned end = mix_held(t, rendered, from, frames, &dry);
        if (used < end)
            used = end;
        if (dry) {
            run_dry(t, now);
            used = mix_tail(t, rendered, used, frames);
        } else {
            drop_oldest(t, (unsigned)(t->phase / frame_unit));
        }
    }
    if (mix && used)
        sound_talker_route(mix, &t->voice, &t->glide, rendered, used);
}

void SOUND_VOICE_CALL sound_voice_mix(struct sound_mix *mix, unsigned frames)
{
    if (mix && frames > sound_block_frames)
        return;
    /* In silence the mixer can advance a second at once. Only a talker
       with sound left needs each block and its starting frame. */
    for (unsigned i = 0; i < sound_voice_talkers; ++i) {
        struct talker *t = &talkers[i];
        for (unsigned at = 0; at < frames && t->on && (t->held || t->tail_left); at += sound_block_frames) {
            unsigned left = frames - at;
            mix_talker(t, mix, sound_device.frame + at, left < sound_block_frames ? left : sound_block_frames);
        }
    }
}
