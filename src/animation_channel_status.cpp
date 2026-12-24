// @flags /O2 /Ob1 /arch:SSE /Gr
/* The test whether an animation channel has stopped playing. */

#include "base_definitions.h"
#include "animation_playback_sampling.h"

// Returns true if bit 0 of flags is clear, or if status_flags marks the channel as stopped (bit 0)
// or the animation as ended (bit 3).
// @retail 0xe6800
inline bool animation_channel_is_stopped(c_animation_channel const *channel)
{
	// Written this way to match the original's code.
	long playing = ((channel->flags & 1) && !(channel->status_flags & 9)) ? 1 : 0;

	return !(byte)playing;
}
