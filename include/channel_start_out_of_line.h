/* Starting an animation channel from a clip and its source in the animation graph. */

#ifndef CHANNEL_START_OUT_OF_LINE_H
#define CHANNEL_START_OUT_OF_LINE_H

#include "animation_state.h"

/* The depth limit keeps channel_start as a call where the original calls it. */
#pragma inline_depth(0)
/* Starts a clip on the channel and returns true if the channel accepts it.
   Without a graph or clip, returns false and leaves the channel alone.
   A new clip starts at frame zero and rate one. The flags can select a variant or delay playback
   by two ticks. set_id, item_index, animation_index and source_kind (e_channel_source_kind) record how the
   clip was found, so that later lookups can identify it. Each is NONE if unused.
   For a clip selected by name, item_index and animation_index are NONE. */
static __forceinline bool channel_start_out_of_line(s_animation_state *state, c_animation_channel *channel,
	c_animation_in_graph animation_id, long set_id, char item_index, char animation_index, char source_kind,
	dword channel_flags)
{
	return state->channel_start(channel, animation_id, set_id, item_index, animation_index,
		source_kind, channel_flags);
}
#pragma inline_depth(255)

#endif
