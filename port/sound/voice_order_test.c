/* Search talks up to five steps long on a manual clock, without a sound card.
   clang -O1 -fms-extensions -Iport/platform -Wno-ignored-attributes -ffunction-sections -Wl,--gc-sections port/sound/voice_order_test.c -o build/voice-order && build/voice-order */
#include "voice_source.c"
#include <stdio.h>

struct IDirectSound sound_device;
/* A single thread drives the clock and the mixer explicitly. */
void sound_lock_and_mix(void) {}

/* No second thread waits for the mixer here. */
void sound_unlock(void) {}

static int heard;

/* Observe the signal before speaker routing. */
void sound_talker_route(struct sound_mix *mix, const struct voice_settings *voice, struct sound_glide *glide,
                        const struct sound_pair *samples, unsigned frames)
{
    for (unsigned i = 0; i < frames; ++i)
        if (samples[i].left != 0)
            heard = 1;
}

/* A complete play step includes the longest lead and fade. A reset
   discards all pending speech. Silence alone must never start a fade. */
int main(void)
{
    static struct sound_mix mix;
    static int16_t loud[voice_lead_least], quiet[10];
    static struct state {
        struct talker talk;
        uint64_t frame;
        int speech;
        char path[6];
    } states[1366]; /* four choices through depth five, plus one candidate */
    for (unsigned i = 0; i < voice_lead_least; ++i)
        loud[i] = 5000;
    sound_voice_enable(0, 1);
    states[0].talk = talkers[0];
    unsigned count = 1;
    for (unsigned at = 0; at < count; ++at) {
        const struct state *s = &states[at];
        unsigned length = strlen(s->path);
        if (length == 5)
            continue;
        for (const char *step_name = "LQRP"; *step_name; ++step_name) {
            struct state *next = &states[count];
            *next = *s;
            next->path[length] = *step_name;
            talkers[0] = s->talk;
            sound_device.frame = s->frame;
            switch (*step_name) {
            case 'L':
                sound_voice_feed(0, loud, voice_lead_least);
                next->speech = 1;
                break;
            case 'Q':
                sound_voice_feed(0, quiet, 10);
                break;
            case 'R':
                sound_voice_enable(0, 0);
                sound_voice_enable(0, 1);
                next->speech = 0;
                break;
            case 'P':
                heard = 0;
                for (unsigned i = 0; i < 200; ++i) {
                    sound_voice_mix(&mix, sound_block_frames);
                    sound_device.frame += sound_block_frames;
                }
                if (!s->speech && s->talk.held && (heard || talkers[0].broken)) {
                    printf("FAIL voice %s (L loud, Q quiet, R reset, P play)\n", next->path);
                    return 1;
                }
                next->speech = 0;
                break;
            }
            next->talk = talkers[0];
            next->frame = sound_device.frame;
            unsigned i = 0;
            while (i < count && (states[i].frame != next->frame || states[i].speech != next->speech ||
                                 memcmp(&states[i].talk, &next->talk, sizeof(next->talk))))
                ++i;
            if (i == count && ++count == sizeof(states) / sizeof(states[0]))
                return 2;
        }
    }
    printf("PASS voice %u states\n", count);
    return 0;
}
