// @flags /O2 /Ob1 /Gr
// The two tests check whether a clip is assigned. A paused channel still has its clip.

#include "animation_channel_state.h"
#include "animation_state.h"

// @retail 0x000b6760
inline bool animation_channel_has_animation(c_animation_channel const *channel)
{
	return channel->graph_tag_index != NONE &&
		channel->animation_id.index != NONE;
}

// Returns true if the state has a graph and its first channel has both a graph and a clip.
// Only the first channel supplies the base animation.
// @retail 0x000b6780
bool animation_state_has_animation(s_animation_state const *state)
{
	return state->graph_tag_index != NONE &&
		state->channels[_animation_channel_base].graph_tag_index != NONE &&
		state->channels[_animation_channel_base].animation_id.index != NONE;
}
