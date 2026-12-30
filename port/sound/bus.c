/* Mixes the input buffers, which play what other sounds send them: the submixes that voices play into
   and the rooms' returns. Each is rendered at most once a block, ahead of those it feeds. Its bus is the sum of
   what it takes in during the block (struct sound_bus). Start at sound_bus_mix at the end. */
#include "routing.h"

/* Each room has four returns, the inputs its echo comes back by: front left,
   front right, rear left and rear right. The first room's have the bins 15 to
   18, the second's 19 to 22 (sound_driver_initialize). */
enum { first_return = 15, returns_per_room = 4, last_return = first_return + sound_rooms * returns_per_room - 1 };

/* Adds B and every live input it feeds to the front of the list HEAD, each one before those it feeds.
   An input that is already in a list stays where it is. So the filter of an input runs at most once a block for
   each path, however many voices and sends play into it. Both paths can share one filter run. */
static void order_bus(LPDIRECTSOUNDBUFFER b, LPDIRECTSOUNDBUFFER *head)
{
    if (b->bus.ordered)
        return;
    b->bus.ordered = 1;
    for (unsigned i = 0; i < b->voice.count; ++i) {
        DWORD bin = b->voice.pairs[i].dwMixBin;
        if (submix_bin(bin))
            for (LPDIRECTSOUNDBUFFER next = sound_device.buffers; next; next = next->next)
                if (buffer_receives(next, bin))
                    order_bus(next, head);
    }
    b->bus.next = *head;
    *head = b;
}

/* A room's echo into its returns: WET into the two in front, WET_BEHIND into
   the rear two. A stopped or muted return is still a configured output; only
   a room with none of its own is heard straight from the front pair. */
void sound_room_return(struct sound_mix *mix, unsigned room, const struct sound_pair *wet,
                       const struct sound_pair *wet_behind, unsigned frames)
{
    unsigned base = first_return + returns_per_room * room;
    int configured = 0;
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next) {
        DWORD bin = b->input_bin;
        if (bin < base || bin >= base + returns_per_room || !(b->flags & (DSBCAPS_FXIN | DSBCAPS_FXIN2)))
            continue;
        configured = 1;
        if (buffer_receives(b, bin)) {
            double level = bin_headroom(sound_device.headroom[bin]);
            struct path_gain gain = plain_gain((struct sound_pair){level, level});
            const struct sound_pair *echo = bin - base < 2 ? wet : wet_behind;
            sound_add_bus(b, echo, echo, frames, &gain, (bin - base) % 2 ? right_channel : left_channel);
        }
    }
    if (!configured) {
        struct path_gain whole = plain_gain((struct sound_pair){1, 1});
        sound_sum_add(mix->dry, wet, frames, &whole, own_channel);
    }
}

/* The effect that takes B's sound from its bin before B reads it, or NULL. */
static struct sound_distortion *effect_before(LPDIRECTSOUNDBUFFER b)
{
    struct sound_image *image = sound_device.image;
    return b->input_bin == bin_radio && image && image->distortion.on ? &image->distortion : NULL;
}

/* Renders the inputs from FIRST up to END, without END, in the order their sounds go through them:
   each one's sum goes through its filter and on to where it plays. From then on the input is CONSUMED:
   it takes in nothing more in this block (sound_add_bus). */
static void render_buses(struct sound_mix *mix, unsigned frames,
                         LPDIRECTSOUNDBUFFER first, LPDIRECTSOUNDBUFFER end)
{
    for (LPDIRECTSOUNDBUFFER b = first; b != end; b = b->bus.next) {
        b->bus.consumed = 1;
        if (b->bus.pending || b->bus.tail) {
            /* The buffer that reads the radio's bin plays to the speakers alone, so its way to the rooms
               needs no distortion. */
            struct sound_distortion *distortion = effect_before(b);
            if (distortion)
                sound_distortion_apply(distortion, b->bus.samples, frames);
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
                    memcpy(b->bus.room, b->bus.samples, frames * sizeof(*b->bus.room));
                b->bus.room_apart = 1;
                sound_filter_apply(&b->bus.direct_filter, &b->voice.filter, 1, 0, b->bus.samples, frames);
                sound_filter_apply(&b->bus.room_filter, &b->voice.filter, 1, 0, b->bus.room, frames);
            }
            const struct route_source input = {
                .voice = &b->voice, .channels = 1, .source = b, .bands = b->bus.bands, .glide = &b->glide
            };
            sound_route_paths(mix, &input, b->bus.samples, room, frames);
            b->bus.tail = sound_filter_tail(&b->bus.direct_filter) || sound_filter_tail(&b->bus.room_filter) ||
                          sound_environment_tail(b->bus.bands) || b->ears[0].tail || b->ears[1].tail ||
                          (distortion && sound_distortion_tail(distortion));
            memset(b->bus.samples, 0, frames * sizeof(*b->bus.samples));
            if (b->bus.room_apart)
                memset(b->bus.room, 0, frames * sizeof(*b->bus.room));
            b->bus.pending = b->bus.room_apart = 0;
        }
    }
}

/* First the inputs that voices play into, then the rooms, which take what
   those send them, and then the rooms' returns with all that they feed. */
void sound_bus_mix(struct sound_mix *mix, unsigned frames)
{
    LPDIRECTSOUNDBUFFER returns = NULL;
    if (sound_device.image) {
        for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next) {
            DWORD bin = b->input_bin;
            if (bin >= first_return && bin <= last_return &&
                sound_device.image->rooms[(bin - first_return) / returns_per_room] && buffer_receives(b, bin))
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
