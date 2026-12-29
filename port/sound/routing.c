/* Routes a block of samples to speakers, rooms and input buffers.
   Start at sound_route_paths for the source's level and position.
   Then follow route_one to the destination of each route. A route is one
   entry in the voice's list, with a bin and a level. The bin selects the
   speakers, the input buffers or the rooms. Each route has space for a
   gain for the speakers or buffers and a separate gain for each room
   (struct sound_glide in state.h). A placed sound's position sets its
   levels. Each changing level glides to its new value.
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
        [bin_centre] = speaker_centre, [bin_low] = speaker_low,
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

/* What a placed source's direction and distance make of its level. Gives its
   left and its right share, the distance's loss in both. WHOLE takes the
   distance's gain alone, and BEYOND_NEAR how many times its near distance the
   source is beyond that, for the rooms' own loss. SPLIT, when given, takes
   the front and the rear share.

   Each pair of shares splits the power by the direction: left and right
   along the listener's side axis, front and rear along the forward one (+X
   and +Z when the listener has none). A source at the listener's own place
   has equal ones.

   A nonfinite projection gives equal shares on that axis. The maximum
   distance and the excess distance for the rooms have finite upper limits.
   Infinity times zero, or over itself, is NaN, and
   one such gain would stay in a room's lines and in a return's filter and
   silence every sound from then on. */
static struct sound_pair spatial_gains(const struct source_settings *source, double *beyond_near,
                                       struct front_rear *split, double *whole)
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
    if (split) {
        double fx = ear->forward.x, fy = ear->forward.y, fz = ear->forward.z;
        double length = sqrt(fx * fx + fy * fy + fz * fz);
        double forward = length > 0 ? (fx * x + fy * y + fz * z) / length : z;
        double along = distance > 0 && isfinite(forward) ? forward / distance : 0;
        along = fmax(-1, fmin(along, 1));
        *split = (struct front_rear){sqrt((1 + along) / 2), sqrt((1 - along) / 2)};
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
    case speaker_centre: return (struct sound_pair){surround, surround};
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
    if (speaker == speaker_centre || speaker == speaker_low) {
        double middle = (gain->left + gain->right) / 2;
        *gain = speaker == speaker_centre ? (struct sound_pair){middle, 0} : (struct sound_pair){0, middle};
        return mix->centre_low;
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
   (sound_driver_initialize). From then on a corner takes its side's share
   times the front's or the rear's (spatial_gains), and the four together have
   the source's whole power. */
static int positional_bin(DWORD bin)
{
    return bin >= bin_front_left && bin <= bin_rear_right;
}

/* Returns whether BIN is the one that feeds the rooms. */
static int rooms_bin(DWORD bin)
{
    return bin == bin_rooms;
}

/* Gliding. The game moves its sounds and sets their levels once a frame of
   its own, and a step from one block to the next would be heard as a click.
   So each path of a route keeps the gain it is going to and the one it set
   out from (struct sound_glide) and takes a straight line between the two.
   All that moves does so: a placed voice's corners and its sends to the rooms,
   the level of a stream into its voice or to the speakers, what an input
   buffer or a room's return sends on, a talker's bins, and the filter for what
   stands between a placed sound and the listener. The glides are part of the
   port's own placing, so they begin once the game has selected the positional
   processing.

   A move that comes before the last one has arrived sets out from where the
   gain is, so a level never jumps. A route whose level goes to nothing glides
   there, keeps its place at zero and glides up from it again. A voice's first
   block, a block after a gap, a route that was given another bin and a gain
   that has arrived take their gain as it is.

   The shortest glide is a block and the longest half a second, in frames.
   GLIDE_STILL counts in frames of the game's. */
enum { glide_least = sound_block_frames, glide_most = sound_output_rate / 2, glide_still = 3 };

/* The bits of ROUTE's paths, as struct sound_glide's KNOWN has them. */
#define all_paths(route) (((1u << route_paths) - 1) << route_paths * (route))

/* The frames that a gain which moves in this block takes to its new value: as
   many as have gone by since the voice's last move. The game moves a voice at
   an even pace, so the gain arrives as the next move comes, and a steady move
   is one line. A voice's first block after a gap counts as a move too.

   If the time at rest exceeds GLIDE_MOST or GLIDE_STILL times the
   interval between the last two commits (device.c), the glide uses
   that interval, subject to the same length limits. A zero interval
   disables the GLIDE_STILL test.
   For the game takes a kind of sound to nothing where a scene cuts to
   another place, and a voice that last moved 0.4 s before must not take
   another 0.4 s to fall silent. */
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

   Both bins carry the same samples. For a placed sound directly to one side,
   the front and rear shares are each the square root of one half. Adding them
   gives about 1.41 times the sound's level.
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

/* The gains of a source of one channel that are still to be added, mostly those of
   its corners. The shares of a bin that fold gives to both sides, as the center's on
   two speakers, are kept here too. Each is a gain for one side of a pair of speakers.
   The four corners of a placed sound take the same samples, and on two speakers they
   go into the same sum. So they wait here for each other, and one pass over the samples
   adds a left and a right one, or two of each. A side's gains keep their order, and
   with it every bit of its sum. */
struct waiting_corners {
    struct sound_pair *sum;                     /* where they go */
    struct side_gain pass[sum_most_passes][2];  /* by the pass and the side */
    unsigned used[2];                           /* how many each side has */
};

/* What the routes of one block have in common. */
struct route_block {
    struct sound_mix *mix;
    const struct route_source *input;
    const struct sound_pair *direct, *room;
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

/* Gives PATH's gain for this block on its way to TO. With glides enabled,
   records that the path was routed and flags the block if its target gain moved. */
static struct path_gain block_gain(struct route_block *block, unsigned path, struct sound_pair to)
{
    struct path_gain gain;
    block->moved |= glide_path(block->glide, path, to, block->frames, block->known, &block->routed, &gain);
    return gain;
}

/* What is lost of a placed sound in this block on WAY: 0 is the direct way,
   1 the one to the rooms, which can lose more with the distance. The game
   mostly moves this loss by a little at a time. But it gives a new one whole
   when the listener is suddenly in another place, and a sound that came out
   from behind a wall in one frame would click. So it glides as the routes'
   gains do. */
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
    sound_sum_add_sides(corners->sum, block->direct, block->frames, corners->pass, passes);
    corners->used[0] = corners->used[1] = 0;
}

/* Keeps the gain FROM to TO for one SIDE of SUM (0 left, 1 right) until add_corners adds it. PATH says how far its
   glide is. A gain of nothing is left out. What waits already is added first if it goes to another sum, or if this
   side has no place left. */
static void keep_corner(struct route_block *block, struct sound_pair *sum, unsigned side, double from, double to,
                        const struct path_gain *path)
{
    struct waiting_corners *corners = &block->corners;
    if (path->done >= path->total)
        from = to;
    if (from == 0 && to == 0)
        return;
    if (corners->sum != sum || corners->used[side] == sum_most_passes)
        add_corners(block);
    corners->sum = sum;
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
    /* It is the gain before the speaker's share that glides. Both ends of the glide then take that share. */
    struct path_gain path = block_gain(block, route_paths * route, gain);
    if (mix->centre_low && channel == own_channel && (speaker == speaker_centre || speaker == speaker_low)) {
        sound_sum_add_middle(mix->centre_low, direct, frames, &path, speaker == speaker_low);
        return;
    }
    struct sound_pair *speaker_sums = mix->centre_low ? own_speaker(mix, speaker, &path.to) : NULL;
    if (speaker_sums) {
        own_speaker(mix, speaker, &path.from);
    } else {
        /* a corner that is scaled goes to its side's speaker whole */
        struct sound_pair share = fold(scale ? speaker % 2 : speaker);
        path.to.left *= share.left;
        path.to.right *= share.right;
        path.from.left *= share.left;
        path.from.right *= share.right;
        speaker_sums = mix->dry;
    }
    /* Only where each side takes its own channel can the corners be added together. */
    if (channel == own_channel) {
        keep_corner(block, speaker_sums, 0, path.from.left, path.to.left, &path);
        keep_corner(block, speaker_sums, 1, path.from.right, path.to.right, &path);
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
    /* The rooms' bin takes a 3D voice at its distance's gain, the same on both
       sides, so a room hears a source as loud whichever way the listener faces.
       A room averages the two sides, so the pan alone would give it only 0.7071
       of the source's level straight ahead and 0.5 directly to one side.
       That is why the port follows the game's own rule: where it shares a sound
       among the four corners itself, it gives this bin the root of the four
       levels' squares added up, with an offset (sound_driver_channel_update, add_sends). */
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

/* A block of one source to all its bins. A source with no list goes to the
   buffer that it was given, its channels at an equal part each, or else to
   the front pair. DIRECT and ROOM are the block for the speakers and for the
   rooms, mostly the same one. */
void sound_route_paths(struct sound_mix *mix, const struct route_source *input,
                       const struct sound_pair *direct, const struct sound_pair *room, unsigned frames)
{
    /* the source's own level, its place and what stands between */
    const struct voice_settings *v = input->voice;
    LPDIRECTSOUNDBUFFER source = input->source;
    double volume = (v->volume ? v->gain : 1) * bin_headroom(v->headroom);
    struct route_block block = {
        .mix = mix, .input = input, .direct = direct, .room = room, .frames = frames, .pan = {1, 1}, .split = {1, 1},
        .whole = 1, .glide = sound_device.places_and_glides ? input->glide : NULL
    };
    if (source && (source->flags & DSBCAPS_CTRL3D)) {
        block.positional = sound_device.places_and_glides;
        block.pan = spatial_gains(&source->spatial, &block.beyond_near, block.positional ? &block.split : NULL,
                                  &block.whole);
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
    if (!volume && !glide)
        return;
    if (!mix->centre_low && v->routed && input->channels == 1)
        block.fold_scale = front_and_rear(v, block.positional ? &block.split : NULL);

    /* its routes */
    int to_buffer = !v->routed && input->output;
    unsigned count = v->routed ? v->count : to_buffer ? input->channels : 2;
    for (unsigned i = 0; i < count; ++i) {
        DWORD bin = v->routed ? v->pairs[i].dwMixBin : to_buffer ? bin_own_buffer : i;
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

    /* A buffer that plays its own samples and has been silent since it started has no gains to go on from: its
       first level is its start and does not glide. The game keeps its impulse buffers playing at no volume. It
       starts a curve by a seek to the first byte and then the full volume (sound_driver_trigger_impulse), and
       the device may or may not have rendered a block in between. */
    if (glide) {
        if (block.moved || glide->at != sound_device.frame || !glide->known)
            glide->moved_at = sound_device.frame;
        glide->known = input->own_samples && starting && !block.sounded ? 0 : block.routed;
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
    sound_route_paths(mix, &input, samples, samples, frames);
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
