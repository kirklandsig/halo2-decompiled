/* The speakers' voice (voice_source.h): each talker's queue of decoded
   samples, when it starts and what it does when it runs dry or is late,
   and its rendering into the device's mix the way the mixer renders a game
   voice of the same format. */
#include "state.h"
#include "voice_source.h"
#include <stdlib.h>

/* A queue holds 1 s. The game sends speech 12 times a second, several blocks
   of 20 ms at a time, and it comes later than that when the network or this
   program was held up. So a talker does not start with its first sample: it
   waits until it holds its LEAD, or until its first sample has waited that
   long. The least is 120 ms, one send and one frame of the game's: the first
   send of a talk holds only 60 ms, and the next comes 83 ms after it.
   - A queue that runs dry in the middle of a word goes on with 60 ms, so
     the silence is short, and the next talk waits 20 ms longer, up to
     400 ms. What comes more than half a second later is the next talk.
     After each talk that did not run dry in a word, and each six seconds
     of one, the wait is 20 ms shorter again.
   - What came late stays late: the queue would keep it until the talker is
     quiet for longer than it holds. So the least that a talker held in six
     seconds is looked at. What that is over 80 ms, and over what its breaks
     have added to its lead, nobody needed: as much is left out of the
     pauses that follow. The 80 ms are one send of the game's: a lost one
     comes every few seconds on a poor network, and what waits covers it.
     (With 40 ms a talk ran dry up to twice as often there, and with two
     seconds in the place of six there was twice the silence.) Past 600 ms
     every fifth block goes, whatever it holds. */
enum {
    voice_ms = sound_voice_rate / 1000,
    voice_capacity = sound_voice_rate,
    voice_block = 20 * voice_ms,
    voice_lead_least = 120 * voice_ms,
    voice_lead_most = 400 * voice_ms,
    voice_again = 60 * voice_ms,  /* the lead after a break */
    voice_apart = sound_output_rate / 2, /* the frames after which a talk is another */
    voice_change = 20 * voice_ms, /* a longer or a shorter wait */
    voice_window = 6000 * voice_ms,
    voice_spare = 80 * voice_ms,
    voice_too_late = 600 * voice_ms,
    voice_join = 5 * voice_ms,  /* two pieces run into one another over this */
    voice_tail = 10 * voice_ms, /* what a word that breaks off fades over */
    voice_step = sound_output_rate / sound_voice_rate, /* frames a sample */
    voice_silent = -10000 /* the game's least volume (voice_observer_compute_mix_bins) */
};

struct talker {
    int on, playing, broken;   /* BROKEN: the last word broke off, and the next sample comes up from silence */
    unsigned first, held;      /* the oldest sample in the ring, how many */
    unsigned waits;            /* the lead, over voice_lead_least */
    unsigned peak;             /* how loud the talk got lately: a block's mean size */
    unsigned window, least;    /* the samples played since the last look at the least it held, and that */
    unsigned late;             /* samples to be left out of its pauses */
    unsigned next_cut;         /* samples until a block may be left out again */
    unsigned tail_left;        /* frames of TAIL still to play */
    uint64_t phase;            /* from the oldest held sample, in frame_unit a sample */
    uint64_t waited_from;      /* the device's frame when the first sample that waits came */
    uint64_t dry_at;           /* and the frame in which the queue ran dry */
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

/* The talker's queue at 8,000 a second, as the mixer steps a voice at its
   rate with no pitch change. */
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
    return level > 60 && level * 4 > t->peak;
}

/* A talker that is late leaves out the block it is about to play. The 5 ms
   on either side of it run into one another, so the cut makes no click. */
static void catch_up(struct talker *t, unsigned frames)
{
    unsigned spare = voice_spare + t->waits, passed = frames / voice_step + 1;
    t->next_cut -= t->next_cut < passed ? t->next_cut : passed;
    t->window += passed;
    if (t->held < t->least)
        t->least = t->held;
    if (t->window >= voice_window) {
        t->late = t->least > spare ? t->least - spare : 0;
        t->window = 0;
        t->least = t->held;
        t->waits -= t->waits < voice_change ? t->waits : voice_change;
    }
    unsigned at = (unsigned)(t->phase / frame_unit);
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
    t->late -= t->late < voice_block ? t->late : voice_block;
    t->least -= t->least < voice_block ? t->least : voice_block;
    t->next_cut = quiet ? voice_join : 4 * voice_block;
}

/* The queue is dry. In the middle of a word its last 10 ms are played
   backwards as they fade, so that the sound neither stops at a step nor
   says anything new. */
static void run_dry(struct talker *t, uint64_t now)
{
    t->broken = spoken(t, loudness(t, t->held + voice_capacity - voice_block, voice_block));
    if (t->broken) {
        t->waits += voice_change;
        if (t->waits > voice_lead_most - voice_lead_least)
            t->waits = voice_lead_most - voice_lead_least;
        for (unsigned i = 0; i < voice_tail; ++i)
            t->tail[i] = (int16_t)(sample(t, t->held + voice_capacity - 1 - i) * (int)(voice_tail - i) / (voice_tail + 1));
        t->tail_left = voice_tail * voice_step;
    } else {
        t->waits -= t->waits < voice_change ? t->waits : voice_change;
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

/* The talker's new list, with every bin kept in the place it has. In a map
   the game leaves the quietest of five speakers out of its list
   (voice_observer_compute_mix_bins), so as a player turns one bin goes, another comes and
   those between them change places. A level glides in its own place only
   (routing.c), so a bin the game now leaves out stays, silent, and a new
   one goes to the end and comes up from silence. A list that names a bin
   twice, or that does not fit with the old one's bins, is taken as it is. */
void SOUND_VOICE_CALL sound_voice_route(unsigned talker, const struct port_dsmixbins *bins)
{
    if (talker >= sound_voice_talkers)
        return;
    sound_lock_and_mix();
    struct voice_settings *voice = &talkers[talker].voice;
    DSMIXBINVOLUMEPAIR pairs[8];
    DWORD used = 0, at, given = bins && PORT_LOAD(DSMIXBINVOLUMEPAIR *, bins->lpMixBinVolumePairs) ? bins->dwMixBinCount : 0;
    int fits = voice->routed && given > 0 && given <= 8;
    for (DWORD i = 0; fits && i < voice->count; ++i) {
        pairs[used] = voice->pairs[i];
        pairs[used++].lVolume = listed(PORT_LOAD(DSMIXBINVOLUMEPAIR *, bins->lpMixBinVolumePairs), given, voice->pairs[i].dwMixBin, &at)
                              ? PORT_LOAD(DSMIXBINVOLUMEPAIR *, bins->lpMixBinVolumePairs)[at].lVolume : voice_silent;
    }
    for (DWORD i = 0; fits && i < given; ++i) {
        const DSMIXBINVOLUMEPAIR *pair = &PORT_LOAD(DSMIXBINVOLUMEPAIR *, bins->lpMixBinVolumePairs)[i];
        if (listed(PORT_LOAD(DSMIXBINVOLUMEPAIR *, bins->lpMixBinVolumePairs), i, pair->dwMixBin, &at))
            fits = 0;
        else if (!listed(voice->pairs, voice->count, pair->dwMixBin, &at)) {
            if (used == 8) {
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
    /* the lock first renders the time already due, so these samples come
       after everything rendered before this moment */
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
        unsigned end = (t->first + t->held) % voice_capacity;
        unsigned part = voice_capacity - end < count ? voice_capacity - end : count;
        memcpy(t->samples + end, samples, part * sizeof(*samples));
        if (part < count)
            memcpy(t->samples, samples + part, (count - part) * sizeof(*samples));
        if (!t->held)
            t->waited_from = sound_device.frame;
        for (unsigned i = 0; i < count; i += voice_block) {
            unsigned here = count - i < voice_block ? count - i : voice_block, level = loudness(t, t->held + i, here);
            t->peak -= t->peak / 50;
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

/* The engine holds a talk back while a piece of it is missing, and has to
   know how long it may: until the speakers have played what they hold. A
   talk that has just run dry in a word has nothing left, and needs the
   next piece at once: only one that is over, or never began, says -1. */
int SOUND_VOICE_CALL sound_voice_left(unsigned talker)
{
    if (talker >= sound_voice_talkers)
        return -1;
    sound_lock_and_mix();
    const struct talker *t = &talkers[talker];
    uint64_t now = sound_device.frame;
    int left = -1;
    if (t->on && t->broken && !t->playing && now - t->dry_at < voice_apart) {
        left = 0;
    } else if (t->on && t->held) {
        unsigned lead = voice_lead_least + t->waits;
        uint64_t starts = t->waited_from + (uint64_t)lead * voice_step;
        left = (int)(t->held / voice_ms);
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
    unsigned at = voice_tail * voice_step - t->tail_left;
    for (unsigned i = 0; i < count; ++i, ++at) {
        unsigned index = at / voice_step;
        int a = t->tail[index], b = index + 1 < voice_tail ? t->tail[index + 1] : 0;
        double value = a + (b - a) * (double)(at % voice_step) / voice_step;
        rendered[from + i].left += value;
        rendered[from + i].right += value;
    }
    t->tail_left -= count;
    return from + count;
}

/* The frame of this block in which a talker that waits begins, FRAMES when
   it goes on waiting: once it holds its lead, or once its first sample has
   waited that long. */
static unsigned start_when_ready(struct talker *t, uint64_t now, unsigned frames)
{
    unsigned from = 0, lead = voice_lead_least + t->waits;
    if (t->waited_from > now + frames)
        t->waited_from = now; /* the device's clock started again */
    if (t->broken && t->waited_from - t->dry_at < voice_apart)
        lead = voice_again;
    if (t->held < lead) {
        uint64_t due = t->waited_from + lead * voice_step;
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
       them; the last sample is held until its end, as a one-shot's is */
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

/* One talker over the block that starts at frame NOW. It goes through
   the device's own routing, as a game voice of one channel
   with no 3D settings and no input buffer: its bins to the speakers, to the
   rooms' shared send, or to the input buffers that receive them. Its levels
   glide as a game voice's do, and a talk that starts has its own from the
   first frame. */
static void mix_talker(struct talker *t, struct sound_mix *mix, uint64_t now, unsigned frames)
{
    struct sound_pair rendered[sound_block_frames];
    memset(rendered, 0, frames * sizeof(*rendered));
    unsigned from = 0, used = mix_tail(t, rendered, 0, frames);
    if (t->held && !t->playing)
        from = start_when_ready(t, now, frames);
    if (t->playing) {
        /* voice mail comes from this PC, so it is never late */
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
