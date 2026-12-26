// @flags /O2 /Ob1 /Gr
// The two tests check whether a clip is assigned. A paused channel still has its clip.

#include "animation_channel_state.h"
#include "animation_state.h"

// @retail 0x000b6760
inline bool animation_channel_has_animation(const s_index_pair *channel)
{
	return ((c_animation_channel const *)channel)->graph_tag_index != NONE &&
		((c_animation_channel const *)channel)->animation_id.index != NONE;
}

// Only the first channel supplies the base animation. The state also needs its own graph.
// @retail 0x000b6780
bool animation_state_has_animation(const s_index_triple *state)
{
	return ((s_animation_state const *)state)->graph_tag_index != NONE &&
		((s_animation_state const *)state)->channels[_animation_channel_base].graph_tag_index != NONE &&
		((s_animation_state const *)state)->channels[_animation_channel_base].animation_id.index != NONE;
}
