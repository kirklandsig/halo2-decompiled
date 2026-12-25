/* What the room settings take from a source's highs and lows, on its way to
   the speakers and on its way to the rooms. */
#include "state.h"
#include <float.h>
#include <math.h>

/* Set BANDS up for a sound that is to come through at LOW, and at HIGH where
   its tone is HZ. A level of the highs is given for its reference frequency,
   so a one-pole low-pass has that level there: tones between are turned down
   less and those above more. Where the highs are to be louder than the lows
   (a room whose highs last longer), or as loud, HIGH is the level they come
   to well above HZ. The sound is HIGH times itself and the rest of LOW times
   its low band, which STEP sets. */
void sound_bands_set(struct sound_bands *bands, double low, double high, double hz)
{
    static const double open_step = 7. / 8;
    double tangent = tan(3.14159265358979323846 * hz / sound_output_rate);
    bands->low = low;
    if (high < .9999 * low) {
        double part = fmax(high / low, .001);
        bands->high = 0;
        tangent *= part / sqrt(1 - part * part);
    } else {
        bands->high = high < 1.0001 * low ? low : high;
    }
    /* as loud as the lows: the band is not heard, and follows the sound for when it is */
    bands->step = bands->high == low ? open_step : tangent / (1 + tangent);
}

/* Each path's two bands: they depend on the room settings alone, so they
   are set with them (each write of a source's settings, buffer.c) and kept
   in ROOM_LEVELS. The reference is the effect's own, 5,000 Hz. */
void sound_room_levels(struct source_settings *source)
{
    const DSI3DL2BUFFER *e = &source->environment;
    for (unsigned path = 0; path < 2; ++path) {
        double obstruction = path ? 0 : e->Obstruction.lHFLevel;
        double occlusion = e->Occlusion.lHFLevel;
        double level = sound_level(path ? e->lRoom : e->lDirect);
        double low = sound_level(obstruction * fmin(1, fmax(0, e->Obstruction.flLFRatio)) +
                                 occlusion * fmin(1, fmax(0, e->Occlusion.flLFRatio)));
        double high = sound_level(obstruction + occlusion + (path ? e->lRoomHF : e->lDirectHF));
        sound_bands_set(&source->room_levels[path], level * low, level * high, 5000);
    }
}

/* The direct path (BANDS[0], DIRECT, OUTPUT[0]) and the reflected path
   (BANDS[1], ROOM, OUTPUT[1]) in one pass: their band states are apart, and
   the two paths' steps overlap in the processor. */
void sound_room_shape(const struct source_settings *source, struct sound_split bands[2][2], double distance,
                      const struct sound_pair *direct, const struct sound_pair *room,
                      struct sound_pair out[2][sound_block_frames], unsigned frames)
{
    const struct sound_bands *levels = source->room_levels;
    double base = 1 / (1 + fmin(fmax(0, source->environment.flRoomRolloffFactor), FLT_MAX) * distance);
    double high[2] = {levels[0].high, levels[1].high * base};
    double rest[2] = {levels[0].low - levels[0].high, (levels[1].low - levels[1].high) * base};
    struct sound_split d0 = bands[0][0], d1 = bands[0][1], r0 = bands[1][0], r1 = bands[1][1];
    for (unsigned i = 0; i < frames; ++i) {
        double l = sound_low_band(&d0, direct[i].left, levels[0].step);
        double r = sound_low_band(&d1, direct[i].right, levels[0].step);
        out[0][i].left = high[0] * direct[i].left + rest[0] * l;
        out[0][i].right = high[0] * direct[i].right + rest[0] * r;
        l = sound_low_band(&r0, room[i].left, levels[1].step);
        r = sound_low_band(&r1, room[i].right, levels[1].step);
        out[1][i].left = high[1] * room[i].left + rest[1] * l;
        out[1][i].right = high[1] * room[i].right + rest[1] * r;
    }
    sound_settle(&d0.low);
    sound_settle(&d1.low);
    sound_settle(&r0.low);
    sound_settle(&r1.low);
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
