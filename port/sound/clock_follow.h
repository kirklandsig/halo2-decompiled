/* Following the clock of the sound card. A card plays a few parts in a
   million faster or slower than the PC's own clock runs, so the sound that
   waits for it shrinks or grows for ever. This looks at how much waits in
   the queue (host_output.c) and in the host, and says when a write should
   leave out or repeat a frame or two. It knows of no thread and no lock:
   the queue has them. */
#ifndef PORT_SOUND_CLOCK_FOLLOW_H
#define PORT_SOUND_CLOCK_FOLLOW_H

/* The most frames that one write leaves out or repeats. */
enum { follow_most_per_write = 2 };

/* A window's mean levels, in frames: the queue's part and the host's. */
struct follow_parts { double queued, held; };

struct clock_follow {
    int begun;              /* the queue's part of the level at first is known */
    double first_queued;    /* that part, in frames */
    int settled;            /* the level to keep is known */
    double level;           /* that level, in frames */
    double queued, held;    /* this window's levels, added up */
    unsigned long samples;  /* how many */
    unsigned long frames;   /* the frames handed on in this window */
    int strikes;            /* windows in a row far from the level to keep: + above it, - below it */
    int active;             /* the sound follows the card's clock now */
    double rate;            /* frames left out (+) or repeated (-) for each frame handed on */
    double owed;            /* left out (+) or repeated (-) still to come */
    struct follow_parts past[2]; /* the last windows kept for comparison, the newest last */
    int known;              /* how many of them there are */
    int moved;              /* the device's own delay may have jumped: the next window says to what */
    double before;          /* the host's part before the jump */
};

/* Clears the measurements and any pending correction. The first new
   window sets the target number of frames in the queue and host together. */
void sound_follow_restart(struct clock_follow *f);

/* How many frames the next write leaves out (+) or repeats (-), with so
   many QUEUED. Call once per write: this spends the correction. */
int sound_follow_change(struct clock_follow *f, unsigned queued);

/* Records how many frames remain in the queue and the host after a write
   of FRAMES. At the end of a measurement window it updates the correction
   for later writes. LEAD is how many frames the queue keeps ahead. */
void sound_follow_look(struct clock_follow *f, unsigned lead, unsigned queued, unsigned held, unsigned frames);

#endif
