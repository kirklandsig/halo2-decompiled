/* Clock the stream oscillators and amplitude envelope on rendered output frames. */
#include "state.h"
#include <math.h>

enum { control_frames = 32, envelope_frames = 512 };

static int amplitude_envelope(const DSENVELOPEDESC *e)
{
    return e->dwEG == DSEG_AMPLITUDE && e->dwMode == DSEG_MODE_ATTACK;
}

double sound_attack_gain(LPDIRECTSOUNDSTREAM s, uint64_t age)
{
    const DSENVELOPEDESC *e = &s->envelope;
    if (!amplitude_envelope(e))
        return 1;
    uint64_t attack = (uint64_t)e->dwAttack * envelope_frames;
    uint64_t elapsed = age - s->envelope_start;
    double sustain = (e->dwSustain < 255 ? e->dwSustain : 255) / 255.0;
    return elapsed < attack ? sustain * elapsed / attack : sustain;
}

/* The caller scales hertz by 65536 / 1500 and delay seconds by 1500. */
static double oscillator(const DSLFODESC *lfo, uint64_t elapsed, unsigned *count)
{
    unsigned until = control_frames - elapsed % control_frames;
    if (*count > until)
        *count = until;
    uint64_t tick = elapsed / control_frames;
    unsigned delay = lfo->dwDelay < 65535 ? lfo->dwDelay : 65535;
    unsigned delta = lfo->dwDelta < 1023 ? lfo->dwDelta : 1023;
    if (tick <= delay)
        return 0;
    unsigned phase = ((tick - delay) * delta) & 65535;
    return sin(phase * (6.2831853071795864769 / 65536));
}

unsigned sound_modulate(LPDIRECTSOUNDSTREAM s, unsigned count)
{
    if ((!s->first && !s->source_tail) || s->pause)
        return count;
    const DSLFODESC *pitch = &s->lfo[1], *combined = &s->lfo[0];
    if (pitch->dwDelta && pitch->lPitchModulation) {
        double wave = oscillator(pitch, s->age - s->lfo_start[1], &count);
        double depth = fmax(-128, fmin(127, pitch->lPitchModulation));
        s->player.step = sound_rate(&s->format, s->pitch + wave * depth * 32);
    }
    s->cutoff_shift = 0;
    s->amplitude = 1;
    if (combined->dwDelta && (combined->lFilterCutOffRange || combined->lAmplitudeModulation)) {
        double wave = oscillator(combined, s->age - s->lfo_start[0], &count);
        s->cutoff_shift = wave * fmax(-128, fmin(127, combined->lFilterCutOffRange)) / 16;
        s->amplitude = pow(10, wave * fmax(-128, fmin(128, combined->lAmplitudeModulation)) / 320);
    }
    if (amplitude_envelope(&s->envelope)) {
        uint64_t attack = (uint64_t)s->envelope.dwAttack * envelope_frames;
        uint64_t age = s->age - s->envelope_start;
        if (!s->flushing && age < attack && count > attack - age)
            count = (unsigned)(attack - age);
    }
    return count;
}

void sound_shape(LPDIRECTSOUNDSTREAM s, struct sound_pair *samples, unsigned count)
{
    double first = sound_attack_gain(s, s->age);
    double last = sound_attack_gain(s, s->age + count);
    if (s->flushing && s->release_frames && amplitude_envelope(&s->envelope)) {
        uint64_t remaining = s->flush_at - sound_device.frame;
        first = s->release_gain * remaining / s->release_frames;
        last = s->release_gain * (remaining - count) / s->release_frames;
    }
    if (first == 1 && last == 1 && s->amplitude == 1)
        return;
    double start = first * s->amplitude;
    double slope = (last - first) * s->amplitude / count;
    for (unsigned i = 0; i < count; ++i) {
        double gain = start + i * slope;
        samples[i].left *= gain;
        samples[i].right *= gain;
    }
}
