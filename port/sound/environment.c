/* Split direct and reflected sound at the driver's reference frequency. */
#include "state.h"
#include <float.h>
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

/* Each path's level, its low band's and its high band's, as gains: they
   depend on the room settings alone, so they are set with them (each
   write of a source's settings, buffer.c) and kept in ROOM_LEVELS. */
void sound_room_levels(struct source_settings *source)
{
    const DSI3DL2BUFFER *e = &source->environment;
    for (unsigned path = 0; path < 2; ++path) {
        double obstruction = path ? 0 : e->Obstruction.lHFLevel;
        double occlusion = e->Occlusion.lHFLevel;
        source->room_levels[path][0] = sound_level(path ? e->lRoom : e->lDirect);
        source->room_levels[path][1] = sound_level(obstruction * fmin(1, fmax(0, e->Obstruction.flLFRatio)) +
                                                   occlusion * fmin(1, fmax(0, e->Occlusion.flLFRatio)));
        source->room_levels[path][2] = sound_level(obstruction + occlusion + (path ? e->lRoomHF : e->lDirectHF));
    }
}

/* The direct path (BANDS[0], DIRECT, OUTPUT[0]) and the reflected path
   (BANDS[1], ROOM, OUTPUT[1]) in one pass. Each value is worked out as it
   was one path at a time and the paths' band states are apart, so the
   result is the same to the bit; the two paths' steps overlap in the
   processor, and a voice's routing takes about a tenth less time
   (2026-12-16). The crossover's coefficient is worked out once (the
   routing runs under the device's lock). */
void sound_room_shape(const struct source_settings *source, struct sound_split bands[2][2], double distance,
                      const struct sound_pair *direct, const struct sound_pair *room,
                      struct sound_pair out[2][sound_block_frames], unsigned frames)
{
    static double coefficient;
    double low[2], high[2];
    for (unsigned path = 0; path < 2; ++path) {
        double base = source->room_levels[path][0];
        if (path)
            base /= 1 + fmin(fmax(0, source->environment.flRoomRolloffFactor), FLT_MAX) * distance;
        low[path] = base * source->room_levels[path][1];
        high[path] = base * source->room_levels[path][2];
    }
    if (!coefficient)
        coefficient = sound_crossover(5000);
    if (direct == room && !memcmp(bands[0], bands[1], sizeof(bands[0]))) {
        /* Both paths bring the same block and their band states are the
           same (to the bit): the reflected path's band steps would repeat
           the direct path's, so they are taken once for both. */
        struct sound_split d0 = bands[0][0], d1 = bands[0][1];
        for (unsigned i = 0; i < frames; ++i) {
            double l = sound_low_band(&d0, direct[i].left, coefficient);
            double r = sound_low_band(&d1, direct[i].right, coefficient);
            out[0][i].left = high[0] * direct[i].left + (low[0] - high[0]) * l;
            out[0][i].right = high[0] * direct[i].right + (low[0] - high[0]) * r;
            out[1][i].left = high[1] * room[i].left + (low[1] - high[1]) * l;
            out[1][i].right = high[1] * room[i].right + (low[1] - high[1]) * r;
        }
        bands[0][0] = bands[1][0] = d0;
        bands[0][1] = bands[1][1] = d1;
        return;
    }
    struct sound_split d0 = bands[0][0], d1 = bands[0][1], r0 = bands[1][0], r1 = bands[1][1];
    for (unsigned i = 0; i < frames; ++i) {
        double l = sound_low_band(&d0, direct[i].left, coefficient);
        double r = sound_low_band(&d1, direct[i].right, coefficient);
        out[0][i].left = high[0] * direct[i].left + (low[0] - high[0]) * l;
        out[0][i].right = high[0] * direct[i].right + (low[0] - high[0]) * r;
        l = sound_low_band(&r0, room[i].left, coefficient);
        r = sound_low_band(&r1, room[i].right, coefficient);
        out[1][i].left = high[1] * room[i].left + (low[1] - high[1]) * l;
        out[1][i].right = high[1] * room[i].right + (low[1] - high[1]) * r;
    }
    bands[0][0] = d0;
    bands[0][1] = d1;
    bands[1][0] = r0;
    bands[1][1] = r1;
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
