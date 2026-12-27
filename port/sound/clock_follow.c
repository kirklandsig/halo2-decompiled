/* When to leave out or to repeat frames, so that the sound keeps pace with
   the card's own clock (clock_follow.h). */
#include "clock_follow.h"
#include "host_output.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The level is looked at in windows of five seconds, longer ones for a long
   queue. Two windows in a row far enough to the same side of the level to keep are a drift. A
   jump in the host alone can be a change to a device with another delay: the
   level to keep then moves with it. */
enum { follow_window_frames = 5 * sound_output_rate };
/* What the queue holds this soon is its usual part. */
enum { follow_first_frames = sound_output_rate / 2 };
static const double follow_gain = 0.1; /* frames a second for each frame of distance */
/* The host's part can change by the frames left out or repeated in a window;
   this many times as much is no drift but a jump. */
static const double follow_jump = 1.5;

void sound_follow_restart(struct clock_follow *f)
{
    memset(f, 0, sizeof(*f));
}

int sound_follow_change(struct clock_follow *f, unsigned queued)
{
    const double most = 2 * follow_most_per_write;
    unsigned frames = queued < sound_host_period ? queued : sound_host_period;
    if (!f->active)
        return 0;
    f->owed = fmax(-most, fmin(f->owed + f->rate * frames, most));
    int change = (int)fmax(-follow_most_per_write, fmin(f->owed, follow_most_per_write));
    unsigned taken = (unsigned)(sound_host_period + change);
    if (!change || (queued < taken ? queued : taken) <= (unsigned)abs(change))
        return 0;
    f->owed -= change;
    return change;
}

/* Compares the mean number of frames in the queue and host with the
   target and updates the correction rate. The first window sets the target.
   If a stalled host lets the queue grow past the threshold in that window,
   use the queue's early average instead. Otherwise the extra delay would
   last for the rest of playback.
   LEAD is the number of frames the queue keeps ahead. The threshold for
   starting correction is a quarter of LEAD or one host write, whichever
   is greater. */
static void end_window(struct clock_follow *f, unsigned lead)
{
    double start = lead / 4.0 > sound_host_period ? lead / 4.0 : sound_host_period;
    double jump = follow_jump * f->frames * follow_most_per_write / sound_host_period;
    struct follow_parts now = {f->queued / f->samples, f->held / f->samples};
    double level = now.queued + now.held, grown = now.queued - f->first_queued;
    f->queued = f->held = 0;
    f->samples = f->frames = 0;
    /* A device with another delay holds more frames or fewer than the one
       before, while the queue's part stays. The level to keep moves by as many,
       which this window is the first to show in full. */
    if (f->moved) {
        f->level += now.held - f->before;
        f->moved = f->known = 0;
    } else if (f->known) {
        const struct follow_parts *then = &f->past[2 - f->known];
        double by = fabs(now.held - then->held);
        if (by > jump && fabs(now.queued - then->queued) < by / 2) {
            f->before = then->held;
            f->moved = 1;
            return;
        }
    }
    f->past[0] = f->past[1];
    f->past[1] = now;
    f->known += f->known < 2;
    if (!f->settled) {
        f->level = grown > start ? level - grown : level;
        f->settled = 1;
        return;
    }
    double off = level - f->level, distance = off < 0 ? -off : off;
    /* Two windows far away on one side start the following; it ends at half
       that distance, and is the slower the nearer the level is to that. */
    if (!f->active) {
        int way = distance <= start ? 0 : off > 0 ? 1 : -1;
        if (!way || (way > 0) != (f->strikes > 0))
            f->strikes = way;
        else
            f->strikes += way;
        f->active = f->strikes >= 2 || f->strikes <= -2;
    } else if (distance < start / 2) {
        f->active = f->strikes = 0;
        f->owed = 0;
    }
    f->rate = f->active ? (off > 0 ? 1 : -1) * (distance - start / 2) * follow_gain / sound_output_rate : 0;
}

void sound_follow_look(struct clock_follow *f, unsigned lead, unsigned queued, unsigned held, unsigned frames)
{
    unsigned long window = 4ul * lead > follow_window_frames ? 4ul * lead : follow_window_frames;
    f->queued += queued;
    f->held += held;
    ++f->samples;
    f->frames += frames;
    if (!f->begun && f->frames >= follow_first_frames) {
        f->first_queued = f->queued / f->samples;
        f->begun = 1;
    }
    if (f->frames >= window)
        end_window(f, lead);
}
