/* Starts an animation channel through s_animation_state::channel_start as a call, for the places where the
   original calls that function instead of expanding it. animation_state.cpp explains its parameters. */

#ifndef CHANNEL_START_OUT_OF_LINE_H
#define CHANNEL_START_OUT_OF_LINE_H

#include "animation_state.h"

#pragma inline_depth(0)
static __forceinline bool channel_start_out_of_line(s_animation_state *state, c_animation_channel *channel,
	c_animation_in_graph animation_id, long unknown08, char unknown0c, char unknown0d, char unknown0e,
	dword channel_flags)
{
	return state->channel_start(channel, animation_id, unknown08, unknown0c, unknown0d, unknown0e, channel_flags);
}
#pragma inline_depth(255)

#endif
