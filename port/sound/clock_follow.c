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
/* Leaving out or repeating frames can change how much the host holds.
   A change greater than this factor times the maximum correction for
   one window suggests a jump in device delay. The queue must also
   change by less than half as much as the host. */
static const double follow_jump = 1.5;

void sound_follow_restart(struct clock_follow *f)
{
    memset(f, 0, sizeof(*f));
}

int sound_follow_change(struct clock_follow *f, unsigned queued)
{
    const double max_owed_frames = 2 * follow_most_per_write;
    unsigned frames = queued < sound_host_period ? queued : sound_host_period;
    if (!f->active)
        return 0;
    f->owed = fmax(-max_owed_frames, fmin(f->owed + f->rate * frames, max_owed_frames));
    int change = (int)fmax(-follow_most_per_write, fmin(f->owed, follow_most_per_write));
    /* Even the shortest corrected period exceeds the two-frame limit.
       Only a short queue can leave too few input frames for gather. */
    if (!change || queued <= (unsigned)abs(change))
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
    double start_threshold = lead / 4.0 > sound_host_period ? lead / 4.0 : sound_host_period;
    double jump = follow_jump * f->frames * follow_most_per_write / sound_host_period;
    struct follow_parts now = {f->queued / f->samples, f->held / f->samples};
    double level = now.queued + now.held;
    double queue_growth = now.queued - f->first_queued;
    f->queued = f->held = 0;
    f->samples = f->frames = 0;
    /* A device with another delay holds more frames or fewer than the one
       before, while the queue's part stays. The level to keep moves by as many,
       which this window is the first to show in full. */
    if (f->moved) {
        f->level += now.held - f->before;
        f->moved = f->known = 0;
    } else if (f->known) {
        const struct follow_parts *oldest_window = &f->past[2 - f->known];
        double host_change = fabs(now.held - oldest_window->held);
        if (host_change > jump && fabs(now.queued - oldest_window->queued) < host_change / 2) {
            f->before = oldest_window->held;
            f->moved = 1;
            return;
        }
    }
    f->past[0] = f->past[1];
    f->past[1] = now;
    f->known += f->known < 2;
    if (!f->settled) {
        f->level = queue_growth > start_threshold ? level - queue_growth : level;
        f->settled = 1;
        return;
    }
    double level_error = level - f->level, distance = fabs(level_error);
    /* Start correcting when two successive checks find the level beyond
       the starting threshold on the same side of the target. A window
       that suggests a jump in device delay skips this check.
       Slow the correction as the distance approaches half the threshold.
       Stop below that point. */
    if (!f->active) {
        int direction = distance <= start_threshold ? 0 : level_error > 0 ? 1 : -1;
        if (!direction || (direction > 0) != (f->strikes > 0))
            f->strikes = direction;
        else
            f->strikes += direction;
        f->active = f->strikes >= 2 || f->strikes <= -2;
    } else if (distance < start_threshold / 2) {
        f->active = f->strikes = 0;
        f->owed = 0;
    }
    f->rate = f->active ? (level_error > 0 ? 1 : -1) * (distance - start_threshold / 2)
                          * follow_gain / sound_output_rate : 0;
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
