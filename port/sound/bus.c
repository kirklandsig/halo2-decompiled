/* The input buffers: the submixes that voices play into and the rooms'
   returns, each rendered once a block, ahead of those it feeds. */
#include "routing.h"

/* Put each live input before the buses it feeds. Multiple voices and
   parallel sends then share one evaluation of each input's filter. */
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

/* Each room has four returns: front left, front right, rear left and rear
   right, in the order the driver gives them the speakers' bins 6 to 9
   (sound_driver_initialize). The rear two take the room's echo for behind. A stopped
   or muted return is still a configured output. */
void sound_room_return(struct sound_mix *mix, unsigned room, const struct sound_pair *wet,
                       const struct sound_pair *wet_behind, unsigned frames)
{
    unsigned base = 15 + 4 * room;
    int configured = 0;
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next) {
        DWORD bin = b->input_bin;
        if (bin < base || bin >= base + 4 || !(b->flags & (DSBCAPS_FXIN | DSBCAPS_FXIN2)))
            continue;
        configured = 1;
        if (buffer_receives(b, bin)) {
            double level = bin_headroom(sound_device.headroom[bin]);
            struct path_gain gain = plain_gain((struct sound_pair){level, level});
            const struct sound_pair *echo = bin - base < 2 ? wet : wet_behind;
            sound_add_bus(b, echo, echo, frames, &gain, (bin - base) % 2 ? right_channel : left_channel);
        }
    }
    if (!configured)
        sound_accumulate(mix->dry, wet, frames, (struct sound_pair){1, 1}, both_ears);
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
            sound_route_paths(mix, &input, b->bus.samples, room, frames);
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
            if (bin >= 15 && bin <= 22 && sound_device.image->rooms[(bin - 15) / 4] && buffer_receives(b, bin))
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
