/* Route filtered voices through live input buffers, room sends and stereo speakers. */
#include "state.h"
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
   lateral one; a coincident source has both at the same level. */
static struct sound_pair spatial_gains(const struct source_settings *source, double *beyond_near,
                                       struct sound_pair *ahead)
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
    *beyond_near = fmax(0, distance / near - 1);
    double far = source->maximum;
    double rolloff = source->own_rolloff ? source->rolloff : ear->rolloff;
    double gain = 1;
    if (distance > near && rolloff > 0) {
        gain = near / (near + rolloff * (distance - near));
        /* The game's distance helper tapers its inverse-distance gain to zero. */
        if (far > 0)
            gain *= distance < far ? (far - distance) / (far - near) : 0;
    }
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

/* A speaker bin's share of each side of the stereo mix. Bin 3 (low
   frequency) and bin 14 (the impulse) take the half-level default; bin 10
   feeds only the rooms (route_paths) and never reaches this. */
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

/* Six speakers: a speaker bin goes to its own channel (struct sound_mix)
   at the side's level the stereo pair's fold starts from, without the
   fold's share: the front bins as the stereo pair has them, the rear bins
   to the rear pair at full level, the centre and the low frequency at the
   mean of the two sides' levels. Bin 14 and the others fold to the front
   pair as with two speakers; 0 for them. */
static int own_speaker(struct sound_mix *mix, DWORD bin, const struct sound_pair *in, unsigned frames,
                       struct sound_pair gain, enum output_side ch)
{
    double middle = (gain.left + gain.right) / 2;
    switch (bin) {
    case 0: case 6: accumulate(mix->dry, in, frames, (struct sound_pair){gain.left, 0}, ch); return 1;
    case 1: case 7: accumulate(mix->dry, in, frames, (struct sound_pair){0, gain.right}, ch); return 1;
    case 2: accumulate(mix->centre, in, frames, (struct sound_pair){middle, 0}, ch); return 1;
    case 3: accumulate(mix->centre, in, frames, (struct sound_pair){0, middle}, ch); return 1;
    case 4: case 8: accumulate(mix->rear, in, frames, (struct sound_pair){gain.left, 0}, ch); return 1;
    case 5: case 9: accumulate(mix->rear, in, frames, (struct sound_pair){0, gain.right}, ch); return 1;
    }
    return 0;
}

/* An input that brings the same block for both paths (DIRECT == ROOM)
   adds the same products in the same order to both sums. While every input
   has, the reflected sum is the direct one, to the bit, so only the direct
   sum is kept. The first input with two blocks first copies the direct sum
   into ROOM (all of it: both are zero past this block's frames), and the
   two sums are kept apart for the rest of the block. */
static void add_bus(LPDIRECTSOUNDBUFFER b, const struct sound_pair *direct, const struct sound_pair *room,
                    unsigned frames, struct sound_pair gain, enum output_side ch)
{
    if (b && !b->paused && !b->bus.consumed) {
        b->bus.pending = 1;
        if (direct != room && !b->bus.room_apart) {
            memcpy(b->bus.room, b->bus.samples, sizeof(b->bus.room));
            b->bus.room_apart = 1;
        }
        accumulate(b->bus.samples, direct, frames, gain, ch);
        if (b->bus.room_apart)
            accumulate(b->bus.room, room, frames, gain, ch);
    }
}

/* The positional bins: front left 6, front right 7, rear left 8, rear
   right 9. The game gives every 3D voice these four at full level, with
   the rooms' bin 10 (sound_driver_voice_create_buffer), and selects the
   light four-channel positional processing at start-up
   (function_21e4b0), leaving the voice's place among the four to the
   device. Once it has, the port's own processing places a 3D source there
   by its direction: its left and right shares are the pan's (above),
   and its front and rear shares split its power by its projection on the
   listener's forward axis, so the four add up to the source's whole power
   (with the pan alone each of the four had a whole side's level: six
   speakers had no front or rear, and the stereo fold, front and rear bins
   added, played 3D sources about 4.6 dB over one bin). */
static int positional_bin(DWORD bin)
{
    return bin >= 6 && bin <= 9;
}

static void route_paths(struct sound_mix *mix, const struct voice_settings *v, unsigned channels,
                        LPDIRECTSOUNDBUFFER source, LPDIRECTSOUNDBUFFER output, struct sound_split bands[2][2],
                        const struct sound_pair *direct, const struct sound_pair *room, unsigned frames)
{
    double volume = (v->volume ? v->gain : 1) * headroom(v->headroom);
    double distance = 0;
    struct sound_pair pan = {1, 1}, ahead = {1, 1};
    int positional = 0;
    if (source && (source->flags & DSBCAPS_CTRL3D)) {
        positional = sound_device.light_spatial;
        pan = spatial_gains(&source->spatial, &distance, positional ? &ahead : NULL);
    }
    struct sound_pair shaped[2][sound_block_frames];
    if (source && source->spatial.environment_set) {
        sound_room_shape(&source->spatial, bands, distance, direct, room, shaped, frames);
        direct = shaped[0];
        room = shaped[1];
    }
    if (!volume)
        return;
    int to_voice = !v->routed && output;
    unsigned count = v->routed ? v->count : (to_voice ? channels : 2);
    for (unsigned i = 0; i < count; ++i) {
        DWORD bin = v->routed ? v->pairs[i].dwMixBin : (to_voice ? 31 : i);
        if (bin >= 32)
            continue;
        double send = volume * headroom(sound_device.headroom[bin]);
        if (v->routed)
            send *= v->levels[i];
        else if (to_voice)
            send /= channels;
        if (!send)
            continue;
        struct sound_pair gain = {pan.left * send, pan.right * send};
        if (positional && positional_bin(bin)) {
            double share = bin < 8 ? ahead.left : ahead.right;
            gain.left *= share;
            gain.right *= share;
        }
        enum output_side ch = channels == 2 ? (i % 2 ? right_channel : left_channel) : both_ears;
        if (bin == 31) {
            add_bus(output, direct, room, frames, gain, ch);
        } else if (numbered(bin)) {
            for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next)
                if (receives(b, bin))
                    add_bus(b, direct, room, frames, gain, ch);
        } else if (bin == 10) {
            /* Bin 10 is the rooms' input, not a speaker. The game routes its
               spatial return for bin 25 to bin 10 alone, with the four
               speaker routes listed and muted, and its positional sends give
               bin 10 the total of their four speaker levels plus an offset of
               its own. So nothing goes from bin 10 straight to the speakers. */
            if (sound_device.image)
                for (unsigned group = 0; group < sound_rooms; ++group) {
                    if (!sound_device.image->rooms[group])
                        continue;
                    double scale = 1 / (1 + sound_room_rolloff(group) * distance);
                    struct sound_pair wet = {gain.left * scale, gain.right * scale};
                    accumulate(mix->send[group], room, frames, wet, ch);
                }
        } else if (mix->centre && own_speaker(mix, bin, direct, frames, gain, ch)) {
            continue;
        } else {
            struct sound_pair speaker = fold(bin);
            gain.left *= speaker.left;
            gain.right *= speaker.right;
            accumulate(mix->dry, direct, frames, gain, ch);
        }
    }
}

void sound_route(struct sound_mix *mix, const struct voice_settings *voice, unsigned channels,
                 LPDIRECTSOUNDBUFFER source, LPDIRECTSOUNDBUFFER output,
                 const struct sound_pair *samples, unsigned frames)
{
    route_paths(mix, voice, channels, source, output, source ? source->bands : NULL, samples, samples, frames);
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

/* The two groups of four are the driver's front and rear room returns.
   A stopped or muted return is still a configured output. */
void sound_room_return(struct sound_mix *mix, unsigned group, const struct sound_pair *wet, unsigned frames)
{
    unsigned base = 15 + 4 * group;
    int configured = 0;
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next) {
        DWORD bin = b->input_bin;
        if (bin < base || bin >= base + 4 || !(b->flags & (DSBCAPS_FXIN | DSBCAPS_FXIN2)))
            continue;
        configured = 1;
        if (receives(b, bin)) {
            double gain = headroom(sound_device.headroom[bin]);
            add_bus(b, wet, wet, frames, (struct sound_pair){gain, gain},
                    (bin - base) % 2 ? right_channel : left_channel);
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
            route_paths(mix, &b->voice, 1, b, NULL, b->bus.bands, b->bus.samples, room, frames);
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
