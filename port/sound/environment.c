/* Dulls a source by what stands between it and the listener. The game gives
   that as the source's environment (DSI3DL2BUFFER). One filter works on the
   direct path to the speakers and one on the way to the rooms
   (docs/mixing.md, "Rooms"). Start at sound_room_levels for the settings and
   at sound_room_shape for the sound. reverb.c uses sound_bands_set too. */
#include "routing.h"
#include <math.h>

/* Set the gains and the step of a one-pole low-pass. For an active filter
   the relative power at HZ is the squared gain ratio, limited to 60 dB
   of loss. For step s = 1 - pole,
   that power is s² / (s² + 4 (1 - s) sin²(pi * Hz / rate)). Solve for
   the positive step without subtracting nearly equal numbers. */
void sound_bands_set(struct sound_bands *bands, double low, double high, double hz, unsigned rate)
{
    bands->low = low;
    if (high < .9999 * low) {
        /* Keep the 60 dB limit. A pole of one would never decay. */
        double ratio = fmax(high / low, .001);
        double a = ratio * sin(3.14159265358979323846 * hz / rate);
        bands->step = 2 * a / (a + sqrt(a * a + (1 - ratio * ratio)));
        bands->high = 0;
    } else {
        /* Equal levels bypass the filter. Keep it close to the input
           so it is ready when the wall loss changes. */
        bands->high = low;
        bands->step = 7. / 8;
    }
}

/* Works out how loud a source's lows and highs come through and keeps it in
   ROOM_LEVELS: entry 0 for the direct path, entry 1 for the way to the rooms.
   An obstruction dulls the direct path alone, an occlusion both. The
   reference for the highs is fixed at 5,000 Hz. The levels depend on
   ENVIRONMENT alone, so buffer.c calls this at each write of it. */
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
        sound_bands_set(&source->room_levels[path], level * low, level * high, 5000, sound_output_rate);
    }
}

/* What the filter of one way does in one frame: the gains of the sound itself
   and of its low band, and the band's step. */
struct way_filter { double high, rest, step; };

static inline __attribute__((always_inline)) struct way_filter filter_at(const struct way_loss *loss, unsigned frame)
{
    struct sound_pair gains = gain_at(&loss->gains, frame);
    return (struct way_filter){gains.left, gains.right, gain_at(&loss->step, frame).left};
}

static int loss_moves(const struct way_loss *loss)
{
    return loss->gains.done < loss->gains.total || loss->step.done < loss->step.total;
}

/* Filters a block for both ways in one pass: DIRECT into OUTPUT[0] for the
   speakers, ROOM into OUTPUT[1] for the rooms. LOSS has what each way takes
   away. BANDS keeps the filters of each way, left and right, from block to
   block. Separate band states let the processor overlap the two ways' steps. */
void sound_room_shape(const struct way_loss loss[loss_ways], struct sound_split bands[loss_ways][2],
                      const struct sound_pair *direct, const struct sound_pair *room,
                      struct sound_pair output[loss_ways][sound_block_frames], unsigned frames)
{
    /* (copies, see gain_at) */
    const struct way_loss direct_loss = loss[0], room_loss = loss[1];
    int moving = loss_moves(&direct_loss) || loss_moves(&room_loss);
    struct way_filter to_ears = filter_at(&direct_loss, 0), to_rooms = filter_at(&room_loss, 0);
    struct sound_split direct_left = bands[0][0], direct_right = bands[0][1];
    struct sound_split room_left = bands[1][0], room_right = bands[1][1];
    for (unsigned i = 0; i < frames; ++i) {
        if (moving) {
            to_ears = filter_at(&direct_loss, i);
            to_rooms = filter_at(&room_loss, i);
        }
        double l = sound_low_band(&direct_left, direct[i].left, to_ears.step);
        double r = sound_low_band(&direct_right, direct[i].right, to_ears.step);
        output[0][i].left = to_ears.high * direct[i].left + to_ears.rest * l;
        output[0][i].right = to_ears.high * direct[i].right + to_ears.rest * r;
        l = sound_low_band(&room_left, room[i].left, to_rooms.step);
        r = sound_low_band(&room_right, room[i].right, to_rooms.step);
        output[1][i].left = to_rooms.high * room[i].left + to_rooms.rest * l;
        output[1][i].right = to_rooms.high * room[i].right + to_rooms.rest * r;
    }
    sound_settle(&direct_left.low);
    sound_settle(&direct_right.low);
    sound_settle(&room_left.low);
    sound_settle(&room_right.low);
    bands[0][0] = direct_left;
    bands[0][1] = direct_right;
    bands[1][0] = room_left;
    bands[1][1] = room_right;
}

extern const double sound_filter_tail_threshold; /* filter.c */

/* Returns 1 while either path still has sound to play after the source ends. */
int sound_environment_tail(const struct sound_split bands[2][2])
{
    for (unsigned path = 0; path < 2; ++path)
        for (unsigned ch = 0; ch < 2; ++ch) {
            const struct sound_split *s = &bands[path][ch];
            if (fabs(s->low) > sound_filter_tail_threshold)
                return 1;
        }
    return 0;
}
