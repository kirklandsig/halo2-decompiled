// @flags /O2 /Ob1 /Gr
/* Two tests whether an animation is there to play: on a channel, and on the first channel of a state. */

#include "base_definitions.h"
#include "animation_channel_state.h"

struct s_index_pair
{
	long index;
	byte unknown04[2];
	short animation_index;
};

struct s_index_triple
{
	long index;
	byte unknown04[2];
	short animation_index;
	byte unknown08[0x60];
	long graph_tag_index;
};

// A channel needs both a graph and an animation within that graph.
// @retail 0x000b6760
inline bool animation_channel_has_animation(const s_index_pair *pair)
{
	return pair->index != NONE && pair->animation_index != NONE;
}

// Only the first channel supplies the base animation. The state also needs its own graph.
// @retail 0x000b6780
bool animation_state_has_animation(const s_index_triple *triple)
{
	return triple->graph_tag_index != NONE && triple->index != NONE && triple->animation_index != NONE;
}
