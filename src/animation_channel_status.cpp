// @flags /O2 /Ob1 /arch:SSE /Gr
/* ANIMATION_CHANNEL_STATUS.CPP: whether an animation channel has stopped playing */

#include "base_definitions.h"
#include "animation_playback_sampling.h"

// Returns true if the channel is inactive, paused or at the end of playback.
// @retail 0xe6800
inline bool animation_channel_is_stopped(c_animation_channel const *channel)
{
	// Retail materializes a full-width 0/1, then tests its low byte.
	long playing = ((channel->flags & 1) && !(channel->status_flags & 9)) ? 1 : 0;

	return !(byte)playing;
}
