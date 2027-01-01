/* Applies a stream's two oscillators and its envelope. One oscillator moves the
   pitch, the other the filter's corner (its cutoff frequency) and the level. The
   envelope raises the level at the start and lowers it during a release.
   In stream.c, sound_stream_mix calls sound_modulate to set the pitch,
   the corner and the level and find how many frames they cover. One mixer
   block can take several such steps. When a step produces samples,
   play_step calls sound_shape to apply the level and the envelope to them.
   sound_stream_interval also calls sound_modulate when varying pitch
   affects the timing of a packet callback.

   The oscillators and the envelope's rise run on the frames that are rendered
   for the stream, so a stream that is paused keeps its place in them. The
   release runs on the device's frames up to flush_at, even during a pause.
   The game's writers give the units and the limits
   (sound_driver_channels.cpp, sound_stream_codecs.cpp). */
#include "state.h"
#include <math.h>

enum { max_delay_ticks = 65535, max_phase_increment = 1023, phase_units_per_turn = 65536,
       phase_mask = phase_units_per_turn - 1 };
/* What a depth of 1 stands for: 32 of the 4,096 pitch steps in an octave, a
   sixteenth of an octave of the filter's corner, an eighth of a decibel. */
enum { pitch_steps = 32, octave_depth = 16, decibel_depth = 8 };
/* The game's limits of a depth. The level's upper one is 128. */
enum { least_depth = -128, most_depth = 127, most_level_depth = 128 };

/* Whether an envelope of the level is set, the one kind that the game uses. */
static int amplitude_envelope(const DSENVELOPEDESC *e)
{
    return e->dwEG == DSEG_AMPLITUDE && e->dwMode == DSEG_MODE_ATTACK;
}

/* Converts the envelope's attack time to output frames before the gain or block length is computed. */
static inline __attribute__((always_inline)) uint64_t attack_frames(const DSENVELOPEDESC *envelope)
{
    return (uint64_t)envelope->dwAttack * sound_attack_frames;
}

/* The envelope's gain at the stream's frame AGE: a straight rise, then the
   level that it holds. 1 without an envelope. */
double sound_attack_gain(LPDIRECTSOUNDSTREAM s, uint64_t age)
{
    const DSENVELOPEDESC *e = &s->envelope;
    if (!amplitude_envelope(e))
        return 1;
    uint64_t attack = attack_frames(e);
    uint64_t elapsed = age - s->envelope_start;
    double sustain = (e->dwSustain < 255 ? e->dwSustain : 255) / 255.0;
    return elapsed < attack ? sustain * elapsed / attack : sustain;
}

/* Gives the oscillator's wave, -1 to 1, ELAPSED frames after its start. The wave
   is a triangle that rises first after dwDelay steps. Each step then adds dwDelta to its
   phase, and 65,536 make a full turn. The wave stands still within a step, so
   COUNT is cut to the step's end. */
static double oscillator(const DSLFODESC *lfo, uint64_t elapsed, unsigned *count)
{
    unsigned until = sound_step_frames - elapsed % sound_step_frames;
    if (*count > until)
        *count = until;
    uint64_t tick = elapsed / sound_step_frames;
    unsigned delay = lfo->dwDelay < max_delay_ticks ? lfo->dwDelay : max_delay_ticks;
    unsigned delta = lfo->dwDelta < max_phase_increment ? lfo->dwDelta : max_phase_increment;
    if (tick <= delay)
        return 0;
    unsigned phase = ((tick - delay) * delta) & phase_mask;
    double quarters = phase * (4.0 / phase_units_per_turn);
    return quarters < 1 ? quarters : quarters < 3 ? 2 - quarters : quarters - 4;
}

/* Sets the pitch, the filter's corner and the target level that the oscillators give
   the stream now, and gives for how many of the next COUNT frames they hold.
   Outside a flush, the count also stops where the envelope's rise ends,
   since its line has a corner there. */
unsigned sound_modulate(LPDIRECTSOUNDSTREAM s, unsigned count)
{
    if ((!s->first && !s->source_tail) || s->pause)
        return count;
    const DSLFODESC *pitch = &s->lfo[1], *combined = &s->lfo[0];
    if (pitch->dwDelta && pitch->lPitchModulation) {
        double wave = oscillator(pitch, s->age - s->lfo_start[1], &count);
        double depth = fmax(least_depth, fmin(most_depth, pitch->lPitchModulation));
        s->player.step = sound_rate(s->pitch + wave * depth * pitch_steps);
    }
    s->cutoff_shift = 0;
    s->previous_amplitude = s->amplitude = 1;
    if (combined->dwDelta && (combined->lFilterCutOffRange || combined->lAmplitudeModulation)) {
        uint64_t elapsed = s->age - s->lfo_start[0];
        double wave = oscillator(combined, elapsed, &count);
        s->cutoff_shift = wave * fmax(least_depth, fmin(most_depth, combined->lFilterCutOffRange)) / octave_depth;
        if (combined->lAmplitudeModulation) {
            double depth = fmax(least_depth, fmin(most_level_depth, combined->lAmplitudeModulation));
            double previous = elapsed < sound_step_frames ? 0 : oscillator(combined, elapsed - sound_step_frames, &count);
            s->previous_amplitude = pow(10, previous * depth / (20 * decibel_depth));
            s->amplitude = pow(10, wave * depth / (20 * decibel_depth));
        }
    }
    if (amplitude_envelope(&s->envelope)) {
        uint64_t attack = attack_frames(&s->envelope);
        uint64_t age = s->age - s->envelope_start;
        if (!s->flushing && age < attack && count > attack - age)
            count = (unsigned)(attack - age);
    }
    return count;
}

/* Glide between the two gains, even when a block begins partway through
   the chip frame. The oscillator runs on the stream's own clock. */
static inline double amplitude(LPDIRECTSOUNDSTREAM s, unsigned i)
{
    int k = (s->age - s->lfo_start[0]) % sound_step_frames + i;
    double slope = (s->amplitude - s->previous_amplitude) / sound_step_frames;
    return s->previous_amplitude + k * slope;
}

/* Target gain for one chip frame. T is zero during the first frame,
   11 at the bend and 15 at silence, in units of the game's release number. */
static double release_target(uint64_t tick, unsigned length)
{
    double t = (double)tick / length;
    double tail = (15.0 * length - tick) / (1024.0 * length);
    return t < 11 ? fmax(tail, exp(-.5 * t)) : tail;
}

/* Glide from the preceding target to this frame's. Count from the
   device clock so neither a pause nor a short mixer block restarts it. */
static void release(LPDIRECTSOUNDSTREAM s, struct sound_pair *samples, unsigned count, uint64_t at)
{
    uint64_t elapsed = s->release_frames - (s->flush_at - at);
    unsigned length = s->release_frames / sound_release_frames;
    uint64_t tick = elapsed / sound_step_frames;
    double from = tick ? release_target(tick - 1, length) : 1;
    for (unsigned i = 0; i < count; ++tick) {
        double to = release_target(tick, length);
        unsigned k = (elapsed + i) % sound_step_frames;
        for (; k < sound_step_frames && i < count; ++k, ++i) {
            double gain = s->release_gain * (from + (to - from) * k / sound_step_frames) * amplitude(s, i);
            samples[i].left *= gain;
            samples[i].right *= gain;
        }
        from = to;
    }
}

/* Applies the envelope and the oscillator's level to a block of samples.
   AT is the device's frame at the first of them. During the rise the
   envelope changes in a straight line from its gain at the start of
   this block to its gain at the start of the next. The oscillator's
   level glides independently. During release the envelope falls
   from its gain at release until the flush cuts the sound off. */
void sound_shape(LPDIRECTSOUNDSTREAM s, struct sound_pair *samples, unsigned count, uint64_t at)
{
    if (s->flushing && s->release_frames && amplitude_envelope(&s->envelope)) {
        release(s, samples, count, at);
        return;
    }
    double first = sound_attack_gain(s, s->age);
    double last = sound_attack_gain(s, s->age + count);
    if (first == 1 && last == 1 && s->previous_amplitude == 1 && s->amplitude == 1)
        return;
    double slope = (last - first) / count;
    for (unsigned i = 0; i < count; ++i) {
        double gain = (first + i * slope) * amplitude(s, i);
        samples[i].left *= gain;
        samples[i].right *= gain;
    }
}
