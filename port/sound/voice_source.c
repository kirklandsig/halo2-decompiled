/* The speakers' voice (voice_source.h): each talker's queue of decoded
   samples, its start and dry rules, and its rendering into the device's
   mix the way the mixer renders a game voice of the same format. */
#include "state.h"
#include "voice_source.h"

/* A queue holds 1 s. A talker starts when it holds 60 ms, or when it holds
   less and nothing more has come for 60 ms of the device's frames. */
enum {
    voice_capacity = sound_voice_rate,
    voice_start = sound_voice_rate * 60 / 1000,
    voice_quiet_frames = sound_output_rate * 60 / 1000
};

struct talker {
    int on, playing;
    unsigned first, held;      /* the oldest sample in the ring, how many */
    uint64_t phase;            /* from the oldest held sample, in frame_unit a sample */
    uint64_t fed_at;           /* the device's frame at the last feed */
    struct voice_settings voice;
    int16_t samples[voice_capacity];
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

void SOUND_VOICE_CALL sound_voice_route(unsigned talker, const struct port_dsmixbins *bins)
{
    if (talker < sound_voice_talkers)
        sound_set_bins(&talkers[talker].voice, bins);
}

void SOUND_VOICE_CALL sound_voice_enable(unsigned talker, int on)
{
    if (talker >= sound_voice_talkers)
        return;
    sound_lock();
    struct talker *t = &talkers[talker];
    t->on = on != 0;
    if (!t->on) {
        t->first = t->held = 0;
        t->playing = 0;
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
    sound_lock();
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
        t->held += count;
        t->fed_at = sound_device.frame;
    }
    sound_unlock();
}

unsigned SOUND_VOICE_CALL sound_voice_held(unsigned talker)
{
    if (talker >= sound_voice_talkers)
        return 0;
    sound_lock();
    unsigned held = talkers[talker].held;
    sound_unlock();
    return held;
}

/* One talker over the block that starts at the device's present frame. */
static void mix_talker(struct talker *t, struct sound_mix *mix, unsigned frames)
{
    uint64_t now = sound_device.frame;
    unsigned from = 0;
    if (!t->playing) {
        if (t->fed_at > now + frames)
            t->fed_at = now; /* the device's clock started again */
        if (t->held < voice_start) {
            uint64_t due = t->fed_at + voice_quiet_frames;
            if (due >= now + frames)
                return;
            from = due > now ? (unsigned)(due - now) : 0;
        }
        t->playing = 1;
        t->phase = 0;
    }
    /* frames until every held sample has played, as sound_mix_span counts
       them; the last sample is held until its end, as a one-shot's is */
    uint64_t end = (uint64_t)t->held * frame_unit;
    uint64_t remaining = 1 + (end - t->phase - 1) / step;
    unsigned count = frames - from;
    if (remaining <= count) {
        count = (unsigned)remaining;
        t->playing = 0;
    }
    if (mix) {
        struct sound_pair rendered[sound_block_frames];
        memset(rendered, 0, from * sizeof(rendered[0]));
        uint64_t phase = t->phase;
        for (unsigned i = from; i < from + count; ++i, phase += step) {
            uint64_t index = phase / frame_unit;
            unsigned fraction = (unsigned)(phase % frame_unit);
            int a = sample(t, index), b = index + 1 < t->held ? sample(t, index + 1) : a;
            double value = a;
            if (fraction) {
                double share = (double)fraction / frame_unit;
                value += (b - a) * share;
            }
            rendered[i] = (struct sound_pair){value, value};
        }
        /* one channel through the device's own routing, as a game voice
           with no 3D settings and no input buffer: its bins to the
           speakers (fold), to the rooms' shared send, or to the input
           buffers that receive them */
        sound_route(mix, &t->voice, 1, NULL, NULL, rendered, from + count);
    }
    t->phase += count * step;
    if (!t->playing) {
        t->first = t->held = 0;
        t->phase = 0;
    } else {
        drop_oldest(t, (unsigned)(t->phase / frame_unit));
    }
}

void SOUND_VOICE_CALL sound_voice_mix(struct sound_mix *mix, unsigned frames)
{
    if (!frames || (mix && frames > sound_block_frames))
        return;
    for (unsigned i = 0; i < sound_voice_talkers; ++i)
        if (talkers[i].on && talkers[i].held)
            mix_talker(&talkers[i], mix, frames);
}
