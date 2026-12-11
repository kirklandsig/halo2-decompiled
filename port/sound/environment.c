/* Split direct and reflected sound at the driver's reference frequency. */
#include "state.h"
#include <math.h>

double sound_crossover(double hz)
{
    double k = tan(3.14159265358979323846 * hz / sound_output_rate);
    return k / (1 + k);
}

double sound_low_band(struct sound_split *s, double input, double coefficient)
{
    s->low = coefficient * (input + s->previous) + (1 - 2 * coefficient) * s->low;
    s->previous = input;
    return s->low;
}

void sound_room_shape(const DSI3DL2BUFFER *e, struct sound_split band[2], unsigned room,
                       double distance, const struct sound_pair *in, struct sound_pair *out, unsigned frames)
{
    double obstruction = room ? 0 : e->Obstruction.lHFLevel;
    double occlusion = e->Occlusion.lHFLevel;
    double base = sound_level(room ? e->lRoom : e->lDirect);
    if (room)
        base /= 1 + fmax(0, e->flRoomRolloffFactor) * distance;
    double low = base * sound_level(obstruction * fmin(1, fmax(0, e->Obstruction.flLFRatio)) +
                                    occlusion * fmin(1, fmax(0, e->Occlusion.flLFRatio)));
    double high = base * sound_level(obstruction + occlusion + (room ? e->lRoomHF : e->lDirectHF));
    double coefficient = sound_crossover(5000);
    for (unsigned i = 0; i < frames; ++i) {
        double l = sound_low_band(&band[0], in[i].left, coefficient);
        double r = sound_low_band(&band[1], in[i].right, coefficient);
        out[i].left = high * in[i].left + (low - high) * l;
        out[i].right = high * in[i].right + (low - high) * r;
    }
}

int sound_environment_tail(const struct sound_split bands[2][2])
{
    for (unsigned path = 0; path < 2; ++path)
        for (unsigned ch = 0; ch < 2; ++ch) {
            const struct sound_split *s = &bands[path][ch];
            if (fabs(s->low) + fabs(s->previous) > 0.000001)
                return 1;
        }
    return 0;
}
