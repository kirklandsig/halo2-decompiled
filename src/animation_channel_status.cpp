// @flags /O2 /Ob1 /arch:SSE /Gr
/* The test whether an animation channel has stopped playing. */

#include "base_definitions.h"
#include "animation_playback_sampling.h"

// Returns true if the channel does not play, is paused or has reached the end of its animation.
// @retail 0xe6800
inline bool animation_channel_is_stopped(c_animation_channel const *channel)
{
	// Written this way to match the original's code.
	long playing = ((channel->flags & k_channel_plays_flag) && !(channel->status_flags & k_channel_stands_still_mask)) ? 1 : 0;

	return !(byte)playing;
}
