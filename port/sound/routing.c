/* Routes a block of samples to speakers, rooms and input buffers.
   Start at sound_route_paths for the source's level and position.
   Then follow route_one to the destination of each route. A route is one
   entry in the voice's list, with a bin and a level. The bin selects the
   speakers, the input buffers or the rooms. Each route has space for a
   gain for the speakers or buffers and a separate gain for each room
   (struct sound_glide in state.h). A placed sound's position sets its
   levels and the delay and filter at each ear (ears.c).
   See docs/mixing.md, "Levels and the way to the speakers" and "Placed sounds". */
#include "routing.h"
#include <float.h>
#include <math.h>

double sound_level(double volume)
{
    if (volume <= sound_silent)
        return 0;
    if (volume >= 0)
        return 1;
    return pow(10, volume / 2000.0);
}

/* Returns the number of the speaker that BIN feeds. Direct and positional
   bins share the same four corners. A bin with no speaker of its own,
   such as the impulse bin, gives sound_output_most_channels. */
static inline __attribute__((always_inline)) unsigned speaker_for_bin(DWORD bin)
{
    static const unsigned char speakers[] = {
        [bin_direct_front_left] = speaker_front_left, [bin_direct_front_right] = speaker_front_right,
        [bin_center] = speaker_center, [bin_low] = speaker_low,
        [bin_direct_rear_left] = speaker_rear_left, [bin_direct_rear_right] = speaker_rear_right,
        [bin_front_left] = speaker_front_left, [bin_front_right] = speaker_front_right,
        [bin_rear_left] = speaker_rear_left, [bin_rear_right] = speaker_rear_right
    };
    return bin <= bin_last_speaker ? speakers[bin] : sound_output_most_channels;
}

/* True for either front or rear speaker. In each pair the odd speaker is on the right. */
static inline __attribute__((always_inline)) int is_corner(unsigned speaker)
{
    return speaker == speaker_front_left || speaker == speaker_front_right ||
           speaker == speaker_rear_left || speaker == speaker_rear_right;
}

/* How a placed source's power is split between the front and the rear. */
struct front_rear { double front, rear; };

/* Returns the share of a bin that goes to each front speaker.
   On two speakers, a mono voice with both front and rear corners uses
   the scales from front_and_rear and sends each corner to its side
   at full strength after scaling. Other rear bins, including a room's
   rear returns, use the rear shares below. The low frequency and the
   impulse go to both sides at half their level. */
static struct sound_pair fold(unsigned speaker)
{
    const double surround = 0.7071067811865475;
    switch (speaker) {
    case speaker_front_left:
        return (struct sound_pair){1, 0};
    case speaker_front_right:
        return (struct sound_pair){0, 1};
    case speaker_center: return (struct sound_pair){surround, surround};
    case speaker_rear_left:
        return (struct sound_pair){surround, 0};
    case speaker_rear_right:
        return (struct sound_pair){0, surround};
    default: return (struct sound_pair){0.5, 0.5};
    }
}

/* Returns whether a corner is one of the two behind the player. */
static int is_rear(unsigned corner)
{
    return corner >= speaker_rear_left;
}

/* Returns the pair of sums in struct sound_mix that holds SPEAKER's channel in a six-speaker mix.
   Converts the two levels in GAIN to a gain for that channel alone. A corner takes its side's level.
   The center and low-frequency channels take the mean of both.
   For other bins it returns NULL and leaves GAIN unchanged. The caller uses fold to route them
   to the front pair as in a two-speaker mix. */
static struct sound_pair *own_speaker(struct sound_mix *mix, unsigned speaker, struct sound_pair *gain)
{
    if (is_corner(speaker)) {
        if (speaker % 2)
            gain->left = 0;
        else
            gain->right = 0;
        return is_rear(speaker) ? mix->rear : mix->dry;
    }
    if (speaker == speaker_center || speaker == speaker_low) {
        double middle = (gain->left + gain->right) / 2;
        *gain = speaker == speaker_center ? (struct sound_pair){middle, 0} : (struct sound_pair){0, middle};
        return mix->center_low;
    }
    return NULL;
}

/* Adds a block to an input buffer's direct and room sums.
   Most sounds supply the same block for both paths (DIRECT == ROOM).
   While all do, the sums are identical bit for bit, so we keep only
   the direct sum. When the first sound supplies different blocks,
   copy the direct sum into the room sum before adding either block.
   Keep separate sums for the rest of the mix. */
void sound_add_bus(LPDIRECTSOUNDBUFFER b, const struct sound_pair *direct, const struct sound_pair *room,
                   unsigned frames, const struct path_gain *gain, enum input_channel ch)
{
    if (b && !b->paused && !b->bus.consumed) {
        b->bus.pending = 1;
        if (direct != room && !b->bus.room_apart) {
            memcpy(b->bus.room, b->bus.samples, frames * sizeof(*b->bus.room));
            b->bus.room_apart = 1;
        }
        sound_sum_add(b->bus.samples, direct, frames, gain, ch);
        if (b->bus.room_apart)
            sound_sum_add(b->bus.room, room, frames, gain, ch);
    }
}

/* Returns whether BIN is one of the four corners of a 3D voice: front left 6,
   front right 7, rear left 8, rear right 9. The game gives each such voice all four at full level
   (sound_driver_voice_create_buffer) and leaves its place among them to the
   device, whose light processing for four channels it selects at its start
   (sound_driver_initialize). */
static int positional_bin(DWORD bin)
{
    return bin >= bin_front_left && bin <= bin_rear_right;
}

/* Returns whether BIN is the one that feeds the rooms. */
static int rooms_bin(DWORD bin)
{
    return bin == bin_rooms;
}

/* Once the game selects positional processing, each change of gain
   glides to its target to avoid a click. Each path keeps its starting
   and target gains in sound_glide. This applies to the speakers, room
   sends and returns, input buffers, talkers and wall filters.

   A new move starts at the gain the previous glide reached. A silent
   route keeps its place at zero so it can glide back up. Use the target
   immediately on the first block, after a gap or after a change of bin.

   A glide lasts from one mixer block to half a second. GLIDE_STILL
   counts game frames. */
enum { glide_least = sound_block_frames, glide_most = sound_output_rate / 2, glide_still = 3 };

/* The bits of ROUTE's paths, as struct sound_glide's KNOWN has them. */
#define all_paths(route) (((1u << route_paths) - 1) << route_paths * (route))

/* Returns the glide length in audio frames. Use the time since the
   last move so a regularly updated gain arrives at its target just
   as the next move begins. A restart after a gap counts as a move.

   After a long pause use the time between the last two commits
   (device.c). A sound that stood still for 0.4 s before a scene
   change should not take another 0.4 s to fade out. */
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

/* Sets GAIN for PATH in this block. Returns true only when a path
   in KNOWN gets a new target. KNOWN can include a new talker route
   that starts at zero.
   With no GLIDE or no previous gain in KNOWN, use TO immediately.
   Otherwise start a glide to a changed target or continue any
   unfinished glide. With GLIDE set, record the path in ROUTED. */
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

/* Whether the block before still had a gain for one of ROUTE's paths, or had
   one on its way. A route whose level is nothing now then glides there. */
static int glide_sounding(const struct sound_glide *glide, unsigned route, uint32_t known)
{
    for (unsigned path = route_paths * route; path < route_paths * route + route_paths; ++path)
        if ((known >> path & 1) && (glide->to[path].left != 0 || glide->to[path].right != 0 ||
                                    glide->done[path] < glide->frames[path]))
            return 1;
    return 0;
}

/* Sets all of a silent route's target gains to zero and gives the bits of its paths.
   The bits include even the paths its bin does not use, so a level that
   comes back can glide up from nothing. */
static uint32_t glide_silent(struct sound_glide *glide, unsigned route)
{
    for (unsigned path = route_paths * route; path < route_paths * route + route_paths; ++path) {
        glide->to[path] = (struct sound_pair){0, 0};
        glide->frames[path] = glide->done[path] = 0;
    }
    return all_paths(route);
}

/* Gives each side's scale for combining a mono voice's front and rear bins on two speakers.
   SPLIT gives the front and rear shares of a 3D voice. For other voices the game sets the shares
   in functions such as add_sends, c_sound_effects::initialize and voice_observer_compute_mix_bins.
   With no front or no rear corner listed,
   both scales are zero and fold supplies the shares.

   A placed sound has the same filtered samples in both bins on a side.
   Adding their equal shares directly would give 1.41 times the intended level.
   The scale brings each side's sum to the square root of the sum of squares, as sound_driver_channel_update
   measures the level across four speakers. On two speakers add_source_mixbins moves a rear sound to the
   front at full level, and add_effect_sends_split omits the rear sends.

   With a front bin listed, a lone rear bin on either side keeps its level. Otherwise a player's voice
   jumps by fold's 3 dB as its quietest bin drops out or returns. */
static struct sound_pair front_and_rear(const struct voice_settings *v, const struct front_rear *split)
{
    double front[2] = {0, 0}, rear[2] = {0, 0};
    enum { front_listed = 1u << 0, rear_listed = 1u << 1 };
    unsigned listed = 0;
    for (unsigned i = 0; i < v->count; ++i) {
        DWORD bin = v->pairs[i].dwMixBin;
        unsigned speaker = speaker_for_bin(bin);
        if (!is_corner(speaker))
            continue;
        unsigned side = speaker % 2, behind = is_rear(speaker);
        double level = v->levels[i] * bin_headroom(sound_device.headroom[bin]);
        if (split && positional_bin(bin))
            level *= behind ? split->rear : split->front;
        (behind ? rear : front)[side] += level;
        listed |= 1u << behind;
    }
    double scale[2] = {0, 0};
    for (unsigned side = 0; side < 2 && listed == (front_listed | rear_listed); ++side) {
        double sum = front[side] + rear[side];
        scale[side] = sum > 0 ? sqrt(front[side] * front[side] + rear[side] * rear[side]) / sum : 1;
    }
    return (struct sound_pair){scale[0], scale[1]};
}

/* Collect the routes that take the same samples to the same pair of
   speakers. On stereo all four corners of a placed sound can travel
   together. Each side's gains keep their order in the sum. */
struct waiting_corners {
    struct sound_pair *sum;                     /* where they go */
    const struct sound_pair *samples;
    struct side_gain pass[sum_most_passes][2];  /* by the pass and the side */
    unsigned used[2];                           /* how many each side has */
};

/* What the routes of one block have in common. */
struct route_block {
    struct sound_mix *mix;
    const struct route_source *input;
    const struct sound_pair *direct, *room, *corners_filtered;
    unsigned frames;
    int positional;         /* a 3D source that the port places; the next four are spatial_gains' answers */
    struct sound_pair pan;
    struct front_rear split;
    double whole, beyond_near;
    struct sound_pair fold_scale; /* front_and_rear's answer */
    struct sound_glide *glide;
    uint32_t known, routed; /* the paths that the block before had, and this one's: a bit for each */
    int moved, sounded;     /* any path's gain moved, any route had a level */
    struct waiting_corners corners;
};

/* Sets the distance gain (WHOLE) and left and right gains (PAN).
   With positional processing, also sets the front and rear shares
   (SPLIT) and returns the angle from ahead in three-degree steps,
   negative to the left. Otherwise pans left or right and returns zero.

   BEYOND_NEAR measures the distance past the near limit in multiples
   of that limit. The rooms use it for extra loss with distance.
   With no direction in the listener's plane, as for a sound directly
   overhead, use straight ahead. Distance still affects both paths.
   Keep nonfinite gains out of the rooms' delay lines. */
static int spatial_gains(struct route_block *block, const struct source_settings *source)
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
    double fx = ear->forward.x, fy = ear->forward.y, fz = ear->forward.z;
    double length = sqrt(fx * fx + fy * fy + fz * fz);
    double forward = length > 0 ? (fx * x + fy * y + fz * z) / length : z;
    if (!isfinite(lateral) || !isfinite(forward))
        lateral = forward = 0;

    double pan = 0;
    int angle = 0;
    if (block->positional) {
        double half_turns = lateral || forward ? atan2(lateral, forward) / 3.141592653589793 : 0;
        angle = (int)(half_turns * ear_half_turn + (half_turns < 0 ? -0.5 : 0.5));
        if (block->mix->rear) {
            /* The rear's fraction of the power goes from zero at 45 degrees
               to one at 135. The console uses horizontal distance for the
               close blend and jumps to the full split at half a meter. */
            double rear = fmin(1, fmax(0, 2 * fabs(half_turns) - 0.5));
            /* Along the world's ground, as in the original. The game keeps
               its listener level, so a tilted head makes no difference. */
            double meters = sqrt(x * x + z * z) * (ear->distance > 0 ? ear->distance : 1);
            if (meters < 0.5)
                rear = ((rear - 0.5) * meters + 1) / 2;
            /* Both pairs hear the same angle mirrored into the front half. */
            if (angle > ear_half_turn / 2)
                angle = ear_half_turn - angle;
            else if (angle < -ear_half_turn / 2)
                angle = -ear_half_turn - angle;
            block->split = (struct front_rear){sqrt(1 - rear), sqrt(rear)};
        } else {
            /* Stereo folds two identical copies on each side. */
            block->split.front = block->split.rear = sqrt(0.5);
        }
    } else if (lateral) {
        pan = lateral / sqrt(lateral * lateral + forward * forward);
        pan = fmax(-1, fmin(pan, 1));
    }

    double near = fmax(0.001, source->minimum);
    block->beyond_near = fmin(fmax(0, distance / near - 1), 1e30);
    double far = fmin(source->maximum, FLT_MAX);
    double rolloff = source->own_rolloff ? source->rolloff : ear->rolloff;
    double gain = 1;
    if (distance > near && rolloff > 0) {
        gain = near / (near + rolloff * (distance - near));
        /* The game's distance helper tapers its inverse-distance gain to zero. */
        if (far > 0)
            gain *= distance < far ? (far - distance) / (far - near) : 0;
    }
    block->whole = gain;
    block->pan = (struct sound_pair){gain * sqrt((1 - pan) / 2), gain * sqrt((1 + pan) / 2)};
    return angle;
}

/* Gives PATH's gain for this block on its way to TO. With glides enabled,
   records that the path was routed and flags the block if its target gain moved. */
static struct path_gain block_gain(struct route_block *block, unsigned path, struct sound_pair to)
{
    struct path_gain gain;
    block->moved |= glide_path(block->glide, path, to, block->frames, block->known, &block->routed, &gain);
    return gain;
}

/* Returns the filter gains and step for the direct path (WAY 0) or
   the path to the rooms (WAY 1). Only the latter has extra loss with
   distance. Glide between settings to avoid a click when a sound
   suddenly comes out from behind a wall. */
static struct way_loss loss_on(struct route_block *block, const struct source_settings *source, unsigned way)
{
    const struct sound_bands *levels = &source->room_levels[way];
    double rolloff = way ? fmin(fmax(0, source->environment.flRoomRolloffFactor), FLT_MAX) : 0;
    double base = 1 / (1 + rolloff * block->beyond_near);
    unsigned path = first_loss_path + loss_paths * way;
    return (struct way_loss){
        .gains = block_gain(block, path, (struct sound_pair){levels->high * base, (levels->low - levels->high) * base}),
        .step = block_gain(block, path + 1, (struct sound_pair){levels->step, levels->step})
    };
}

/* Adds the block to the send for each active room. The sends glide
   separately since each room has a loss with distance of its own. */
static void route_to_rooms(struct route_block *block, unsigned route, enum input_channel channel,
                           struct sound_pair gain)
{
    if (!sound_device.image)
        return;
    for (unsigned room = 0; room < sound_rooms; ++room) {
        if (!sound_device.image->rooms[room])
            continue;
        double scale = 1 / (1 + sound_room_rolloff(room) * block->beyond_near);
        struct sound_pair wet = {gain.left * scale, gain.right * scale};
        struct path_gain path = block_gain(block, route_paths * route + 1 + room, wet);
        sound_sum_add(block->mix->send[room], block->room, block->frames, &path, channel);
    }
}

/* Adds the corners that wait to their sum. */
static void add_corners(struct route_block *block)
{
    struct waiting_corners *corners = &block->corners;
    unsigned passes = corners->used[0] > corners->used[1] ? corners->used[0] : corners->used[1];
    if (!passes)
        return;
    for (unsigned side = 0; side < 2; ++side)
        for (unsigned i = corners->used[side]; i < passes; ++i)
            corners->pass[i][side] = (struct side_gain){0, 0, 0, 0};
    sound_sum_add_sides(corners->sum, corners->samples, block->frames, corners->pass, passes);
    corners->used[0] = corners->used[1] = 0;
}

/* Keeps the gain FROM to TO for one SIDE of SUM (0 left, 1 right) until add_corners adds it. PATH says how far its
   glide is. A gain of nothing is left out. Add what waits before the samples or the sum change or a side fills up. */
static void keep_corner(struct route_block *block, struct sound_pair *sum, const struct sound_pair *samples,
                        unsigned side, double from, double to, const struct path_gain *path)
{
    struct waiting_corners *corners = &block->corners;
    if (path->done >= path->total)
        from = to;
    if (from == 0 && to == 0)
        return;
    if (corners->sum != sum || corners->samples != samples || corners->used[side] == sum_most_passes)
        add_corners(block);
    corners->sum = sum;
    corners->samples = samples;
    corners->pass[corners->used[side]++][side] = (struct side_gain){from, to, path->done, path->total};
}

/* Adds the block to the sums of the speakers that BIN feeds. A placed voice's corner first takes its front or
   rear share. A bin with no speaker of its own in this mix goes to the front pair (fold). */
static void route_to_speakers(struct route_block *block, unsigned route, enum input_channel channel,
                              struct sound_pair gain, DWORD bin)
{
    struct sound_mix *mix = block->mix;
    const struct sound_pair *direct = block->direct;
    unsigned frames = block->frames;
    unsigned speaker = speaker_for_bin(bin);
    if (block->positional && is_corner(speaker))
        direct = block->corners_filtered;
    if (block->positional && positional_bin(bin)) {
        double share = is_rear(speaker) ? block->split.rear : block->split.front;
        gain.left *= share;
        gain.right *= share;
    }
    double scale = 0;
    if (is_corner(speaker))
        scale = speaker % 2 ? block->fold_scale.right : block->fold_scale.left;
    if (scale) {
        gain.left *= scale;
        gain.right *= scale;
    }
    /* The glide includes the front or rear share and any scale from
       front_and_rear. Map both ends of the glide to the speakers below. */
    struct path_gain path = block_gain(block, route_paths * route, gain);
    if (mix->center_low && channel == own_channel && (speaker == speaker_center || speaker == speaker_low)) {
        sound_sum_add_middle(mix->center_low, direct, frames, &path, speaker == speaker_low);
        return;
    }
    struct sound_pair *speaker_sums = mix->center_low ? own_speaker(mix, speaker, &path.to) : NULL;
    if (speaker_sums) {
        own_speaker(mix, speaker, &path.from);
    } else {
        /* A scaled corner goes to its side's front speaker at full level. */
        if (scale)
            speaker = speaker % 2 ? speaker_front_right : speaker_front_left;
        struct sound_pair share = fold(speaker);
        path.to.left *= share.left;
        path.to.right *= share.right;
        path.from.left *= share.left;
        path.from.right *= share.right;
        speaker_sums = mix->dry;
    }
    /* Only where each side takes its own channel can the corners be added together. */
    if (channel == own_channel) {
        keep_corner(block, speaker_sums, direct, 0, path.from.left, path.to.left, &path);
        keep_corner(block, speaker_sums, direct, 1, path.from.right, path.to.right, &path);
    } else {
        sound_sum_add(speaker_sums, direct, frames, &path, channel);
    }
}

/* Into the one buffer that a stream was given, or into every buffer that
   listens to BIN. */
static void route_to_buffers(struct route_block *block, unsigned route, enum input_channel channel,
                             struct sound_pair gain, DWORD bin)
{
    struct path_gain path = block_gain(block, route_paths * route, gain);
    if (bin == bin_own_buffer) {
        sound_add_bus(block->input->output, block->direct, block->room, block->frames, &path, channel);
        return;
    }
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next)
        if (buffer_receives(b, bin))
            sound_add_bus(b, block->direct, block->room, block->frames, &path, channel);
}

/* One route of the source, to BIN at the level SEND. */
static void route_one(struct route_block *block, unsigned route, DWORD bin, double send)
{
    struct sound_glide *glide = block->glide;
    if (glide) {
        if (glide->bin[route] != bin)
            block->known &= ~all_paths(route);
        glide->bin[route] = bin;
    }
    if (!send && !(glide && glide_sounding(glide, route, block->known))) {
        if (glide)
            block->routed |= glide_silent(glide, route);
        return;
    }
    block->sounded = 1;
    struct sound_pair gain = {block->pan.left * send, block->pan.right * send};
    /* The room hears the whole source before the two ears, at the same
       level whichever way the listener faces (sound_driver_channel_update). */
    if (block->positional && rooms_bin(bin))
        gain.left = gain.right = block->whole * send;
    /* a sound of two channels gives its left and its right in turn, in the list's order */
    enum input_channel channel = block->input->channels == 2 ? (route % 2 ? right_channel : left_channel) : own_channel;
    if (bin == bin_own_buffer || submix_bin(bin))
        route_to_buffers(block, route, channel, gain, bin);
    else if (rooms_bin(bin))
        route_to_rooms(block, route, channel, gain);
    else
        route_to_speakers(block, route, channel, gain, bin);
}

/* Routes one block to all the source's bins. With no bin list, send
   equal shares of each channel to the assigned buffer, or play to the
   front pair if there is no buffer. DIRECT and ROOM usually point to
   the same samples. */
void sound_route_paths(struct sound_mix *mix, const struct route_source *input,
                       const struct sound_pair *direct, const struct sound_pair *room, unsigned frames)
{
    /* the source's own level, its place and what stands between */
    const struct voice_settings *v = input->voice;
    LPDIRECTSOUNDBUFFER source = input->source;
    /* A voice loses hundredths of a decibel. Only bins count bits.
       The game sets voice headroom to zero, so it can use the cached gain. */
    double volume = v->volume ? v->gain : 1;
    if (v->headroom)
        volume = sound_level((double)v->volume - v->headroom);
    struct route_block block = {
        .mix = mix, .input = input, .direct = direct, .room = room, .frames = frames, .pan = {1, 1}, .split = {1, 1},
        .whole = 1, .glide = sound_device.places_and_glides ? input->glide : NULL
    };
    int angle = 0;
    if (source && (source->flags & DSBCAPS_CTRL3D)) {
        block.positional = sound_device.places_and_glides;
        angle = spatial_gains(&block, &source->spatial);
    }
    /* what the last block's glides reached counts only when that block ended where this one begins */
    struct sound_glide *glide = block.glide;
    if (glide && glide->at == sound_device.frame)
        block.known = glide->known;
    int starting = !block.known;
    struct sound_pair shaped[loss_ways][sound_block_frames];
    if (source && source->spatial.environment_set) {
        const struct way_loss loss[loss_ways] = {loss_on(&block, &source->spatial, 0), loss_on(&block, &source->spatial, 1)};
        sound_room_shape(loss, input->bands, direct, room, shaped, frames);
        block.direct = shaped[0];
        block.room = shaped[1];
    }
    /* Each side's two corners share one ear filter, after the wall loss. */
    struct sound_pair filtered[sound_block_frames];
    if (block.positional) {
        block.moved |= sound_ear_filter(&source->ears, angle, starting, block.direct, filtered, frames);
        block.corners_filtered = filtered;
    }
    if (!volume && !glide)
        return;
    if (!mix->center_low && v->routed && input->channels == 1)
        block.fold_scale = front_and_rear(v, block.positional ? &block.split : NULL);

    /* its routes */
    int to_buffer = !v->routed && input->output;
    unsigned count = v->routed ? v->count : to_buffer ? input->channels : 2;
    for (unsigned i = 0; i < count; ++i) {
        DWORD bin;
        if (v->routed)
            bin = v->pairs[i].dwMixBin;
        else if (to_buffer)
            bin = bin_own_buffer;
        else
            bin = i ? bin_direct_front_right : bin_direct_front_left;
        if (bin >= bins)
            continue;
        double send = volume * bin_headroom(sound_device.headroom[bin]);
        if (v->routed)
            send *= v->levels[i];
        else if (to_buffer)
            send /= input->channels;
        route_one(&block, i, bin, send);
    }
    add_corners(&block);

    /* A buffer playing its own samples starts at its first audible
       level. The game keeps impulse buffers playing silently, then seeks
       to the start and raises the volume (sound_driver_trigger_impulse).
       A silent block between those calls must not cause a fade-in. */
    if (glide) {
        if (block.moved || starting)
            glide->moved_at = sound_device.frame;
        glide->known = input->own_samples && starting && !block.sounded ? 0 : block.routed;
        glide->at = sound_device.frame + frames;
    }
}

/* Routes a buffer's own samples from sound_buffer_mix. Pad a placed
   sound's last block with silence so the ears can play delayed samples,
   even in a block with no new input. */
void sound_route(struct sound_mix *mix, const struct voice_settings *voice, unsigned channels,
                 LPDIRECTSOUNDBUFFER source, const struct sound_pair *samples, unsigned frames)
{
    const struct route_source input = {
        .voice = voice, .channels = channels, .source = source, .own_samples = 1,
        .bands = source ? source->bands : NULL, .glide = source ? &source->glide : NULL
    };
    if (source && (source->flags & DSBCAPS_CTRL3D) && sound_device.places_and_glides && frames < mix->frames) {
        struct sound_pair padded[sound_block_frames];
        memcpy(padded, samples, frames * sizeof(*samples));
        memset(padded + frames, 0, (mix->frames - frames) * sizeof(*samples));
        sound_route_paths(mix, &input, padded, padded, mix->frames);
    } else {
        sound_route_paths(mix, &input, samples, samples, frames);
    }
}

/* Sets the starting gain of a new route in a talker's list to zero (voice_source.c).
   If the talker is playing continuously with glides enabled, its level glides up from nothing. */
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
    sound_route_paths(mix, &input, samples, samples, frames);
}

void sound_stream_route(LPDIRECTSOUNDSTREAM stream, struct sound_mix *mix, const struct sound_pair *samples,
                        unsigned frames)
{
    const struct route_source input = {
        .voice = &stream->voice, .channels = stream->format.wave.nChannels,
        .output = stream->output, .glide = &stream->glide
    };
    sound_route_paths(mix, &input, samples, samples, frames);
}
