// @flags /O2 /Ob1 /arch:SSE /Gr
/* The test whether an animation channel has stopped playing. */

#include "base_definitions.h"
#include "animation_playback_sampling.h"

// True when the channel does not play (bit 0 of flags), was stopped (bit 0 of status_flags) or has reached
// the end of its animation (bit 3).
// @retail 0xe6800
inline bool animation_channel_is_stopped(c_animation_channel const *channel)
{
	// Written this way to match the original's code.
	long playing = ((channel->flags & 1) && !(channel->status_flags & 9)) ? 1 : 0;

	return !(byte)playing;
}
