/* Route filtered voices through live input buffers, room sends and stereo speakers. */
#include "state.h"
#include <float.h>
#include <math.h>

double sound_level(double volume)
{
    if (volume <= -6400) return 0;
    if (volume >= 0) return 1;
    return pow(10, volume / 2000.0);
}

static double headroom(DWORD bits)
{
    return 1.0 / (1u << (bits < 7 ? bits : 7));
}

/* AHEAD, when given, takes the source's front and rear shares: the equal
   power split of its direction's projection on the listener's forward
   axis (+Z when the listener has none), clamped to [-1, 1] like the
   lateral one; a coincident source has both at the same level. WHOLE
   takes the source's level before any share of it: its distance gain.
   A place or a distance at infinity counts as a very large one, here and
   for a room's distance loss: infinity times zero, or over itself, is not
   a number, and one such gain stays in a room's lines and in a return's
   filter and silences every sound from then on. */
static struct sound_pair spatial_gains(const struct source_settings *source, double *beyond_near,
                                       struct sound_pair *ahead, double *whole)
{
    const struct listener_settings *ear = &sound_device.listener;
    double x = (double)source->position.x - ear->position.x;
    double y = (double)source->position.y - ear->position.y;
    double z = (double)source->position.z - ear->position.z;
    double distance = sqrt(x * x + y * y + z * z);
    /* The game has already converted both vectors to the same Y-up frame. */
    double rx = (double)ear->up.y * ear->forward.z - (double)ear->up.z * ear->forward.y;
    double ry = (double)ear->up.z * ear->forward.x - (double)ear->up.x * ear->forward.z;
    double rz = (double)ear->up.x * ear->forward.y - (double)ear->up.y * ear->forward.x;
    double width = sqrt(rx * rx + ry * ry + rz * rz);
    double lateral = width > 0 ? (rx * x + ry * y + rz * z) / width : x;
    double pan = distance > 0 && isfinite(lateral) ? lateral / distance : 0;
    pan = fmax(-1, fmin(pan, 1));
    if (ahead) {
        double fx = ear->forward.x, fy = ear->forward.y, fz = ear->forward.z;
        double length = sqrt(fx * fx + fy * fy + fz * fz);
        double forward = length > 0 ? (fx * x + fy * y + fz * z) / length : z;
        double along = distance > 0 && isfinite(forward) ? forward / distance : 0;
        along = fmax(-1, fmin(along, 1));
        *ahead = (struct sound_pair){sqrt((1 + along) / 2), sqrt((1 - along) / 2)};
    }

    double near = fmax(0.001, source->minimum);
    *beyond_near = fmin(fmax(0, distance / near - 1), 1e30);
    double far = fmin(source->maximum, FLT_MAX);
    double rolloff = source->own_rolloff ? source->rolloff : ear->rolloff;
    double gain = 1;
    if (distance > near && rolloff > 0) {
        gain = near / (near + rolloff * (distance - near));
        /* The game's distance helper tapers its inverse-distance gain to zero. */
        if (far > 0)
            gain *= distance < far ? (far - distance) / (far - near) : 0;
    }
    *whole = gain;
    return (struct sound_pair){gain * sqrt((1 - pan) / 2), gain * sqrt((1 + pan) / 2)};
}

static int numbered(DWORD bin)
{
    return bin >= 11 && bin < 31 && bin != 14;
}

static int receives(LPDIRECTSOUNDBUFFER b, DWORD bin)
{
    return b->input_bin == bin && (b->flags & (DSBCAPS_FXIN | DSBCAPS_FXIN2)) &&
           b->playing && !b->paused;
}

/* A speaker bin's share of each side of the stereo mix. A rear bin's is
   for a voice that has no bin in front, as a room's rear returns; for one
   that has, see front_and_rear. Bin 3 (low frequency) and bin 14 (the
   impulse) take the half-level default; bin 10 feeds only the rooms
   (route_paths) and never reaches this. */
static struct sound_pair fold(DWORD bin)
{
    const double surround = 0.7071067811865475;
    switch (bin) {
    case 0: case 6: return (struct sound_pair){1, 0};
    case 1: case 7: return (struct sound_pair){0, 1};
    case 2: return (struct sound_pair){surround, surround};
    case 4: case 8: return (struct sound_pair){surround, 0};
    case 5: case 9: return (struct sound_pair){0, surround};
    default: return (struct sound_pair){0.5, 0.5};
    }
}

/* A mono bus can already carry a different spatial gain for each ear.
   A stereo voice selects one channel for each send, in list order.
   A side with no gain is left out: most speaker bins fold to one side only.
   Adding a zero product changes no sum, as the mix starts at plus zero, so
   with double arithmetic (SSE2, as the port builds) the mix is the same to
   the bit; on the x87 unit only the last bits of some values can move. */
enum output_side { both_ears, left_channel, right_channel };
static void accumulate(struct sound_pair *dest, const struct sound_pair *in, unsigned frames,
                       struct sound_pair gain, enum output_side ch)
{
    if (gain.left != 0 && gain.right != 0) {
        for (unsigned i = 0; i < frames; ++i) {
            dest[i].left += gain.left * (ch == right_channel ? in[i].right : in[i].left);
            dest[i].right += gain.right * (ch == left_channel ? in[i].left : in[i].right);
        }
    } else if (gain.left != 0) {
        for (unsigned i = 0; i < frames; ++i)
            dest[i].left += gain.left * (ch == right_channel ? in[i].right : in[i].left);
    } else if (gain.right != 0) {
        for (unsigned i = 0; i < frames; ++i)
            dest[i].right += gain.right * (ch == left_channel ? in[i].left : in[i].right);
    }
}

/* A gliding gain: frame K of a glide of TOTAL frames is still BACK of the
   way from its end (UNIT is one frame's share, 1.0 / TOTAL), and the gain
   there is the end's less that share of the way from the start. The
   glide's last frame, and any after it, has the end's gain itself. */
static double glide_back(unsigned k, unsigned total, double unit)
{
    return k < total ? (double)(total - 1 - k) * unit : 0;
}

static double glide_gain(double from, double to, double back)
{
    return to - (to - from) * back;
}

/* As accumulate, for a gain on its way: each side's gain goes in a
   straight line from FROM to TO over TOTAL frames, of which DONE came in
   the blocks before. A side at zero at both ends is left out, as
   accumulate leaves out a side with no gain. */
static void accumulate_moving(struct sound_pair *dest, const struct sound_pair *in, unsigned frames,
                              struct sound_pair from, struct sound_pair to, unsigned done, unsigned total,
                              enum output_side ch)
{
    int left = from.left != 0 || to.left != 0, right = from.right != 0 || to.right != 0;
    double unit = 1.0 / total;
    for (unsigned i = 0; i < frames; ++i) {
        double back = glide_back(done + i, total, unit);
        if (left)
            dest[i].left += glide_gain(from.left, to.left, back) * (ch == right_channel ? in[i].right : in[i].left);
        if (right)
            dest[i].right += glide_gain(from.right, to.right, back) *
                             (ch == left_channel ? in[i].left : in[i].right);
    }
}

/* A path's gain for one block: TO, or a glide from FROM to TO over TOTAL
   frames of which DONE came in the blocks before (routing a gain that has
   arrived, or that does not glide, has DONE == TOTAL == 0). */
struct path_gain {
    struct sound_pair from, to;
    unsigned done, total;
};

static struct path_gain plain_gain(struct sound_pair gain)
{
    return (struct path_gain){gain, gain, 0, 0};
}

static void accumulate_path(struct sound_pair *dest, const struct sound_pair *in, unsigned frames,
                            const struct path_gain *gain, enum output_side ch)
{
    if (gain->done < gain->total)
        accumulate_moving(dest, in, frames, gain->from, gain->to, gain->done, gain->total, ch);
    else
        accumulate(dest, in, frames, gain->to, ch);
}

/* A mono submix can already carry a different signal for each ear.
   Average the two routed samples for a single speaker. */
static void accumulate_middle(struct sound_pair *dest, const struct sound_pair *samples, unsigned frames,
                              const struct path_gain *gain, int low_frequency)
{
    double unit = gain->done < gain->total ? 1.0 / gain->total : 0;
    for (unsigned i = 0; i < frames; ++i) {
        struct sound_pair scale = gain->to;
        unsigned frame = gain->done + i;
        if (frame < gain->total) {
            double back = glide_back(frame, gain->total, unit);
            scale.left = glide_gain(gain->from.left, scale.left, back);
            scale.right = glide_gain(gain->from.right, scale.right, back);
        }
        double mean = (samples[i].left * scale.left + samples[i].right * scale.right) * 0.5;
        if (low_frequency)
            dest[i].right += mean;
        else
            dest[i].left += mean;
    }
}

/* Six speakers: a speaker bin goes to its own channel (struct sound_mix)
   at the side's level the stereo pair's fold starts from, without the
   fold's share: the front bins as the stereo pair has them, the rear bins
   to the rear pair at full level, the centre and the low frequency at the
   mean of the two sides' levels. Gives the bin's sums and turns GAIN into
   its gain there; bin 14 and the others fold to the front pair as with
   two speakers: NULL for them, GAIN as it was. */
static struct sound_pair *own_speaker(struct sound_mix *mix, DWORD bin, struct sound_pair *gain)
{
    double middle = (gain->left + gain->right) / 2;
    switch (bin) {
    case 0: case 6: *gain = (struct sound_pair){gain->left, 0}; return mix->dry;
    case 1: case 7: *gain = (struct sound_pair){0, gain->right}; return mix->dry;
    case 2: *gain = (struct sound_pair){middle, 0}; return mix->centre;
    case 3: *gain = (struct sound_pair){0, middle}; return mix->centre;
    case 4: case 8: *gain = (struct sound_pair){gain->left, 0}; return mix->rear;
    case 5: case 9: *gain = (struct sound_pair){0, gain->right}; return mix->rear;
    }
    return NULL;
}

/* An input that brings the same block for both paths (DIRECT == ROOM)
   adds the same products in the same order to both sums. While every input
   has, the reflected sum is the direct one, to the bit, so only the direct
   sum is kept. The first input with two blocks first copies the direct sum
   into ROOM (all of it: both are zero past this block's frames), and the
   two sums are kept apart for the rest of the block. */
static void add_bus(LPDIRECTSOUNDBUFFER b, const struct sound_pair *direct, const struct sound_pair *room,
                    unsigned frames, const struct path_gain *gain, enum output_side ch)
{
    if (b && !b->paused && !b->bus.consumed) {
        b->bus.pending = 1;
        if (direct != room && !b->bus.room_apart) {
            memcpy(b->bus.room, b->bus.samples, sizeof(b->bus.room));
            b->bus.room_apart = 1;
        }
        accumulate_path(b->bus.samples, direct, frames, gain, ch);
        if (b->bus.room_apart)
            accumulate_path(b->bus.room, room, frames, gain, ch);
    }
}

/* The positional bins: front left 6, front right 7, rear left 8, rear
   right 9. The game gives every 3D voice these four at full level, with
   the rooms' bin 10 (sound_driver_voice_create_buffer), and selects the
   light four-channel positional processing at start-up
   (sound_driver_initialize), leaving the voice's place among the four to the
   device. Once it has, the port's own processing places a 3D source there
   by its direction: its left and right shares are the pan's (above),
   and its front and rear shares split its power by its projection on the
   listener's forward axis, so the four add up to the source's whole power
   (with the pan alone each of the four would have a whole side's level,
   and six speakers no front or rear). */
static int positional_bin(DWORD bin)
{
    return bin >= 6 && bin <= 9;
}

/* The rooms' bin 10 of a 3D voice the port places. Where the game places
   a sound among the four speakers itself (sound_driver_channel_update's four-speaker
   sends), it gives bin 10 the root of the four speaker levels' squares
   added up, plus an offset of its own (add_sends): the sound's whole
   power, wherever it is. The port's four shares squared add up to the
   source's distance gain squared, so by the same rule the rooms take the
   source at that gain, the same on both sides: a room hears a source as
   loud whichever way the listener faces. (With the pan alone the rooms,
   which take the mean of the two sides, had a source ahead at 0.7071 of
   its level and one to a side at 0.5, 3 to 6 dB under the sounds the game
   places itself, and moving as the listener turned.) */
static int rooms_bin(DWORD bin)
{
    return bin == 10;
}

/* A voice's gains glide. The game moves a source or turns the listener at
   its own calls, once a frame of its own (it commits them together,
   sound_driver_end_frame), and it sets levels at its own calls too: each frame's
   update of a sound (sound_driver_channel_update) gives a stream's level into its
   voice's bin, the sound's gain as the game works it out
   (the 3D voice itself has no loss with distance: sound_driver_voice_new),
   or the volume of a stream that plays straight to the speakers; and
   before its commit the game sets each room return's volume by what
   surrounds the listener (sound_driver_end_frame). So every gain changed in one
   step at a block's first frame: a jump in the sound's level, however
   smoothly the game moved it. Once the game has selected its positional
   processing (the port's own processing, which these glides are part of),
   each path of each route keeps the gain it is going to and the one it set
   out from (struct sound_glide): a placed voice's four positional gains and
   its send to each room, a stream's routes to a voice or to the speakers,
   a return's speakers, a submix's sends. When a block finds a path's gain
   moved, the path sets out from the gain it has reached, in a straight
   line (accumulate_moving), and takes until the game's next move over it,
   as the device can tell:
   - as long as the voice's last move is old (its first block after a gap
     counts as a move): the game moves a moving voice at an even pace, so
     the gain arrives as the next move comes, and a steady move is one
     line, not a ramp and a flat each frame of the game;
   - for a voice at rest longer than glide_still frames of the game or than
     glide_most (half a second), one frame of the game, the frames between
     its last two commits (device.c): the soonest the next move can come.
     Such a move is no step of a steady one. The game cuts a kind of sound
     to nothing where a scene cuts to another place, and a voice that last
     moved 0.4 s before must not take another 0.4 s to fall silent.
   Either time is held between glide_least (a block: no move is quicker
   than the one-block glide was) and glide_most (so no gain is ever more
   than half a second behind the game). The device times all of it on its
   own frame clock. A move that comes before the last one has arrived sets
   out from where the gain is, so the level never jumps. A route whose
   level goes to nothing glides there and keeps its place at zero, so a
   level that comes back from nothing glides up from it. A voice's first
   block, a block after a gap, a route given another bin, and a gain that
   has arrived take the plain path, with the arithmetic of one that never
   moved.
   A buffer that plays its own samples and has routed no level since it
   started (its data, its play or a seek forgot its gains, or it came back
   after a gap) keeps them forgotten while every route of it is at nothing,
   so its first level is its start and takes the plain path: the game's
   impulse buffers play silence from its start-up at no volume, and the
   game starts each one's curve by rewriting it while paused, seeking it to
   its first byte and setting its volume to full (sound_driver_trigger_impulse). With
   the silent routes kept known, that start glided up over a block whenever
   the device rendered no frame in the short pause, and over a block after
   one silent frame whenever it rendered one between the seek and the
   volume. */
enum { glide_least = sound_block_frames, glide_most = sound_output_rate / 2, glide_still = 3 };

/* The frames a gain that moves in this block takes to its new value. */
static unsigned glide_length(const struct sound_glide *glide)
{
    uint64_t since = sound_device.frame - glide->moved_at;
    if (since > glide_most || (sound_device.pace && since > glide_still * sound_device.pace))
        since = sound_device.pace;
    return since > glide_most ? glide_most : since < glide_least ? glide_least : (unsigned)since;
}

/* PATH's gain at the last frame rendered. */
static struct sound_pair glide_reached(const struct sound_glide *glide, unsigned path)
{
    struct sound_pair from = glide->from[path], to = glide->to[path];
    unsigned done = glide->done[path], total = glide->frames[path];
    if (!done || done >= total)
        return to;
    double back = glide_back(done - 1, total, 1.0 / total);
    return (struct sound_pair){glide_gain(from.left, to.left, back), glide_gain(from.right, to.right, back)};
}

/* PATH's gain this block, now TO: plain where its gain was not known
   (KNOWN, the paths the block before routed), a glide where it moved or is
   on its way. Notes the path in ROUTED and gives whether it moved. With no
   GLIDE every gain is plain. */
static int glide_path(struct sound_glide *glide, unsigned path, struct sound_pair to, unsigned frames,
                      uint32_t known, uint32_t *routed, struct path_gain *gain)
{
    int moved = 0;
    *gain = plain_gain(to);
    if (!glide)
        return 0;
    if (!(known >> path & 1)) {
        glide->frames[path] = glide->done[path] = 0;
    } else if (glide->to[path].left != to.left || glide->to[path].right != to.right) {
        glide->from[path] = glide_reached(glide, path);
        glide->frames[path] = glide_length(glide);
        glide->done[path] = 0;
        moved = 1;
    }
    glide->to[path] = to;
    *routed |= 1u << path;
    gain->total = glide->frames[path];
    gain->done = glide->done[path];
    if (gain->done < gain->total) {
        gain->from = glide->from[path];
        glide->done[path] = gain->total - gain->done > frames ? gain->done + frames : gain->total;
    }
    return moved;
}

/* Whether ROUTE's paths were routed by the block before at a gain other
   than zero, or are still on their way: a route whose level is now nothing
   glides there. */
static int glide_sounding(const struct sound_glide *glide, unsigned route, uint32_t known)
{
    for (unsigned path = 3 * route; path < 3 * route + 3; ++path)
        if ((known >> path & 1) && (glide->to[path].left != 0 || glide->to[path].right != 0 ||
                                    glide->done[path] < glide->frames[path]))
            return 1;
    return 0;
}

/* A route whose level is nothing and which has arrived there: its paths
   stay known at zero (all three, whichever it has), so that a level that
   comes back glides up from nothing. Gives the paths. */
static uint32_t glide_silent(struct sound_glide *glide, unsigned route)
{
    for (unsigned path = 3 * route; path < 3 * route + 3; ++path) {
        glide->to[path] = (struct sound_pair){0, 0};
        glide->frames[path] = glide->done[path] = 0;
    }
    return 7u << 3 * route;
}

/* A sound of one channel whose list has front and rear bins stands among
   the four: a 3D voice, whose AHEAD shares are given, a sound the game
   places itself (add_sends) or another player's voice (voice_observer_compute_mix_bins). On
   two speakers a side's front and rear come out of the one in front, where
   the same samples twice would add up by their size, up to 1.21 times the
   level the sound was given. The game counts the level of a sound at four
   speakers as the root of their squares added up (sound_driver_channel_update), and for
   two speakers its own sends move a sound from behind to the front as loud
   as it is and never give a sound to both (add_source_mixbins,
   add_effect_sends_split). So the two shares of a side are scaled to come
   to the root of their squares there: a placed sound is as loud on two
   speakers wherever it stands, and never louder than its level. A side
   with a rear bin alone keeps that bin's level: a player's voice loses its
   quietest bin from the list and gets it back as it moves, and must not
   jump by the 3 dB of the fold. Gives each side's scale, or 0 for a voice
   that has no bin in front or none behind, whose shares are the fold's. */
static struct sound_pair front_and_rear(const struct voice_settings *v, const struct sound_pair *ahead)
{
    double front[2] = {0, 0}, rear[2] = {0, 0};
    unsigned listed = 0;
    for (unsigned i = 0; i < v->count; ++i) {
        DWORD bin = v->pairs[i].dwMixBin;
        if (bin > 9 || bin == 2 || bin == 3)
            continue;
        unsigned side = bin % 2, behind = bin == 4 || bin == 5 || bin >= 8;
        double level = v->levels[i] * headroom(sound_device.headroom[bin]);
        if (ahead && positional_bin(bin))
            level *= behind ? ahead->right : ahead->left;
        (behind ? rear : front)[side] += level;
        listed |= 1u << behind;
    }
    double scale[2] = {0, 0};
    for (unsigned side = 0; side < 2 && listed == 3; ++side) {
        double both = front[side] + rear[side];
        scale[side] = both > 0 ? sqrt(front[side] * front[side] + rear[side] * rear[side]) / both : 1;
    }
    return (struct sound_pair){scale[0], scale[1]};
}

/* A voice can feed another buffer, a numbered bus, the rooms or the speakers.
   Only a buffer playing its own samples starts at its first audible gain. */
struct route_source {
    const struct voice_settings *voice;
    unsigned channels;
    LPDIRECTSOUNDBUFFER source, output;
    struct sound_split (*bands)[2];
    struct sound_glide *glide;
    int own_samples;
};

/* One block of a voice on its way to the bins, and where the voice stands. Each
   route has three glide paths, one direct and one per room: the paths known at
   the start are kept apart from those routed in this block. */
struct route_block {
    struct sound_mix *mix;
    const struct sound_pair *direct, *room;
    unsigned frames, channels;
    LPDIRECTSOUNDBUFFER output; /* takes bin 31 */
    struct sound_glide *glide;
    uint32_t known, routed;
    int positional;               /* the game's own selection places it */
    double distance;
    double whole;                 /* its level before the pan */
    struct sound_pair pan, ahead; /* its sides; its shares ahead and behind */
    struct sound_pair both;       /* a front pair and a rear one as one pair */
};

/* Bin 10 feeds only the rooms. Each send glides separately because each
   room has its own loss with distance. */
static int route_to_rooms(struct route_block *block, unsigned route, enum output_side channel,
                          struct sound_pair gain)
{
    if (!sound_device.image)
        return 0;
    int moves = 0;
    unsigned frames = block->frames;
    struct path_gain path;
    for (unsigned group = 0; group < sound_rooms; ++group) {
        if (!sound_device.image->rooms[group])
            continue;
        double scale = 1 / (1 + sound_room_rolloff(group) * block->distance);
        struct sound_pair wet = {gain.left * scale, gain.right * scale};
        moves |= glide_path(block->glide, 3 * route + 1 + group, wet, frames, block->known, &block->routed, &path);
        accumulate_path(block->mix->send[group], block->room, frames, &path, channel);
    }
    return moves;
}

static int route_to_speakers(struct route_block *block, unsigned route, enum output_side channel,
                             struct sound_pair gain, DWORD bin)
{
    struct sound_mix *mix = block->mix;
    const struct sound_pair *direct = block->direct;
    unsigned frames = block->frames;
    struct path_gain path;
    double scale = bin > 9 || bin == 2 || bin == 3 ? 0 : bin % 2 ? block->both.right : block->both.left;
    if (scale) {
        gain.left *= scale;
        gain.right *= scale;
    }
    /* the gain before the speaker's share glides, and both ends
       take the share */
    int moves = glide_path(block->glide, 3 * route, gain, frames, block->known, &block->routed, &path);
    if (mix->centre && channel == both_ears && (bin == 2 || bin == 3)) {
        accumulate_middle(mix->centre, direct, frames, &path, bin == 3);
        return moves;
    }
    struct sound_pair *speaker_sums = mix->centre ? own_speaker(mix, bin, &path.to) : NULL;
    if (speaker_sums) {
        own_speaker(mix, bin, &path.from);
    } else {
        struct sound_pair speaker = scale ? fold(bin % 2) : fold(bin);
        path.to.left *= speaker.left;
        path.to.right *= speaker.right;
        path.from.left *= speaker.left;
        path.from.right *= speaker.right;
        speaker_sums = mix->dry;
    }
    accumulate_path(speaker_sums, direct, frames, &path, channel);
    return moves;
}

/* One route of the block to its bin, at the level SEND before the voice's place
   is counted in. The answer: whether a gain is still on its way. */
static int route_to_bin(struct route_block *block, unsigned route, DWORD bin, double send)
{
    struct sound_pair gain = {block->pan.left * send, block->pan.right * send};
    if (block->positional && positional_bin(bin)) {
        double share = bin < 8 ? block->ahead.left : block->ahead.right;
        gain.left *= share;
        gain.right *= share;
    } else if (block->positional && rooms_bin(bin)) {
        gain.left = gain.right = block->whole * send;
    }
    enum output_side channel = block->channels == 2 ? (route % 2 ? right_channel : left_channel) : both_ears;
    if (bin == 10)
        return route_to_rooms(block, route, channel, gain);
    if (bin != 31 && !numbered(bin))
        return route_to_speakers(block, route, channel, gain, bin);
    struct path_gain path;
    int moves = glide_path(block->glide, 3 * route, gain, block->frames, block->known, &block->routed, &path);
    if (bin == 31) {
        add_bus(block->output, block->direct, block->room, block->frames, &path, channel);
        return moves;
    }
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next)
        if (receives(b, bin))
            add_bus(b, block->direct, block->room, block->frames, &path, channel);
    return moves;
}

static void route_paths(struct sound_mix *mix, const struct route_source *input,
                        const struct sound_pair *direct, const struct sound_pair *room, unsigned frames)
{
    const struct voice_settings *v = input->voice;
    LPDIRECTSOUNDBUFFER source = input->source;
    double volume = (v->volume ? v->gain : 1) * headroom(v->headroom);
    struct sound_glide *glide = sound_device.light_spatial ? input->glide : NULL;
    struct route_block block = {.mix = mix, .direct = direct, .room = room, .frames = frames, .channels = input->channels,
                                .output = input->output, .glide = glide, .whole = 1, .pan = {1, 1}, .ahead = {1, 1}};
    if (source && (source->flags & DSBCAPS_CTRL3D)) {
        block.positional = sound_device.light_spatial;
        block.pan = spatial_gains(&source->spatial, &block.distance, block.positional ? &block.ahead : NULL, &block.whole);
    }
    struct sound_pair shaped[2][sound_block_frames];
    if (source && source->spatial.environment_set) {
        sound_room_shape(&source->spatial, input->bands, block.distance, direct, room, shaped, frames);
        block.direct = shaped[0];
        block.room = shaped[1];
    }
    if (!volume && !glide)
        return;
    if (!mix->centre && v->routed && input->channels == 1)
        block.both = front_and_rear(v, block.positional ? &block.ahead : NULL);
    if (glide && glide->at == sound_device.frame)
        block.known = glide->known;
    int to_voice = !v->routed && input->output;
    unsigned count = v->routed ? v->count : (to_voice ? input->channels : 2);
    int moves = 0, starting = !block.known, sounded = 0;
    for (unsigned i = 0; i < count; ++i) {
        DWORD bin = v->routed ? v->pairs[i].dwMixBin : (to_voice ? 31 : i);
        if (bin >= 32)
            continue;
        if (glide) {
            if (glide->bin[i] != bin)
                block.known &= ~(7u << 3 * i);
            glide->bin[i] = bin;
        }
        double send = volume * headroom(sound_device.headroom[bin]);
        if (v->routed)
            send *= v->levels[i];
        else if (to_voice)
            send /= input->channels;
        if (!send && !(glide && glide_sounding(glide, i, block.known))) {
            if (glide)
                block.routed |= glide_silent(glide, i);
            continue;
        }
        sounded = 1;
        moves |= route_to_bin(&block, i, bin, send);
    }
    if (glide) {
        if (moves || glide->at != sound_device.frame || !glide->known)
            glide->moved_at = sound_device.frame;
        glide->known = input->own_samples && starting && !sounded ? 0 : block.routed;
        glide->at = sound_device.frame + frames;
    }
}

/* A buffer that plays its own samples (sound_buffer_mix). */
void sound_route(struct sound_mix *mix, const struct voice_settings *voice, unsigned channels,
                 LPDIRECTSOUNDBUFFER source, const struct sound_pair *samples, unsigned frames)
{
    const struct route_source input = {
        .voice = voice, .channels = channels, .source = source, .own_samples = 1,
        .bands = source ? source->bands : NULL, .glide = source ? &source->glide : NULL
    };
    route_paths(mix, &input, samples, samples, frames);
}

/* A route that joins a talker's list while it plays: it was silent until
   now, so its level glides up from nothing. */
void sound_glide_joins(struct sound_glide *glide, unsigned route, DWORD bin)
{
    glide->bin[route] = bin;
    glide->known |= glide_silent(glide, route);
}

/* Another player's voice (voice_source.c): one channel to its bins. */
void sound_talker_route(struct sound_mix *mix, const struct voice_settings *voice, struct sound_glide *glide,
                        const struct sound_pair *samples, unsigned frames)
{
    const struct route_source input = {.voice = voice, .channels = 1, .glide = glide};
    route_paths(mix, &input, samples, samples, frames);
}

void sound_stream_route(LPDIRECTSOUNDSTREAM stream, struct sound_mix *mix, const struct sound_pair *samples,
                        unsigned frames)
{
    const struct route_source input = {
        .voice = &stream->voice, .channels = stream->format.wave.nChannels,
        .output = stream->output, .glide = &stream->glide
    };
    route_paths(mix, &input, samples, samples, frames);
}

/* Put each live input before the buses it feeds. Multiple voices and
   parallel sends then share one evaluation of each input's filter. */
static void order_bus(LPDIRECTSOUNDBUFFER b, LPDIRECTSOUNDBUFFER *head)
{
    if (b->bus.ordered)
        return;
    b->bus.ordered = 1;
    for (unsigned i = 0; i < b->voice.count; ++i) {
        DWORD bin = b->voice.pairs[i].dwMixBin;
        if (numbered(bin))
            for (LPDIRECTSOUNDBUFFER next = sound_device.buffers; next; next = next->next)
                if (receives(next, bin))
                    order_bus(next, head);
    }
    b->bus.next = *head;
    *head = b;
}

/* Each room has four returns: front left, front right, rear left and rear
   right, in the order the driver gives them the speakers' bins 6 to 9
   (sound_driver_initialize). The rear two take the room's echo for behind. A stopped
   or muted return is still a configured output. */
void sound_room_return(struct sound_mix *mix, unsigned group, const struct sound_pair *wet,
                       const struct sound_pair *wet_behind, unsigned frames)
{
    unsigned base = 15 + 4 * group;
    int configured = 0;
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next) {
        DWORD bin = b->input_bin;
        if (bin < base || bin >= base + 4 || !(b->flags & (DSBCAPS_FXIN | DSBCAPS_FXIN2)))
            continue;
        configured = 1;
        if (receives(b, bin)) {
            double level = headroom(sound_device.headroom[bin]);
            struct path_gain gain = plain_gain((struct sound_pair){level, level});
            const struct sound_pair *echo = bin - base < 2 ? wet : wet_behind;
            add_bus(b, echo, echo, frames, &gain, (bin - base) % 2 ? right_channel : left_channel);
        }
    }
    if (!configured)
        accumulate(mix->dry, wet, frames, (struct sound_pair){1, 1}, both_ears);
}

static void render_buses(struct sound_mix *mix, unsigned frames,
                         LPDIRECTSOUNDBUFFER first, LPDIRECTSOUNDBUFFER end)
{
    for (LPDIRECTSOUNDBUFFER b = first; b != end; b = b->bus.next) {
        b->bus.consumed = 1;
        if (b->bus.pending || b->bus.tail) {
            /* With one sum for both paths and the two filters in the same
               state (to the bit), the two filters would give the same
               block and end in the same state: one runs, its state is
               copied, and the bus routes the one block as both paths. */
            const struct sound_pair *room = b->bus.room;
            if (!b->bus.room_apart &&
                !memcmp(&b->bus.direct_filter, &b->bus.room_filter, sizeof(b->bus.room_filter))) {
                sound_filter_apply(&b->bus.direct_filter, &b->voice.filter, 1, 0, b->bus.samples, frames);
                memcpy(&b->bus.room_filter, &b->bus.direct_filter, sizeof(b->bus.room_filter));
                room = b->bus.samples;
            } else {
                if (!b->bus.room_apart)
                    memcpy(b->bus.room, b->bus.samples, sizeof(b->bus.room));
                b->bus.room_apart = 1;
                sound_filter_apply_two(&b->bus.direct_filter, &b->bus.room_filter, &b->voice.filter, 1, 0,
                                       b->bus.samples, b->bus.room, frames);
            }
            const struct route_source input = {
                .voice = &b->voice, .channels = 1, .source = b, .bands = b->bus.bands, .glide = &b->glide
            };
            route_paths(mix, &input, b->bus.samples, room, frames);
            b->bus.tail = sound_filter_tail(&b->bus.direct_filter) || sound_filter_tail(&b->bus.room_filter) ||
                          sound_environment_tail(b->bus.bands);
            memset(b->bus.samples, 0, frames * sizeof(*b->bus.samples));
            if (b->bus.room_apart)
                memset(b->bus.room, 0, frames * sizeof(*b->bus.room));
            b->bus.pending = b->bus.room_apart = 0;
        }
    }
}

void sound_bus_mix(struct sound_mix *mix, unsigned frames)
{
    LPDIRECTSOUNDBUFFER returns = NULL;
    if (sound_device.image) {
        for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next) {
            DWORD bin = b->input_bin;
            if (bin >= 15 && bin <= 22 && sound_device.image->rooms[(bin - 15) / 4] && receives(b, bin))
                order_bus(b, &returns);
        }
    }
    LPDIRECTSOUNDBUFFER first = returns;
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next)
        if (b->bus.pending || (b->bus.tail && !b->paused))
            order_bus(b, &first);
    render_buses(mix, frames, first, returns);
    sound_room_mix(mix, frames);
    render_buses(mix, frames, returns, NULL);
    for (LPDIRECTSOUNDBUFFER b = first; b; b = b->bus.next)
        b->bus.consumed = b->bus.ordered = 0;
}
