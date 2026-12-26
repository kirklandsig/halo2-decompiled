/* A channel can keep its animation even while playback is stopped. */

#ifndef ANIMATION_CHANNEL_STATUS_H
#define ANIMATION_CHANNEL_STATUS_H

class c_animation_channel;

/* True if playback is disabled, paused or ended. A channel about to end still plays its last tick. */
bool __fastcall animation_channel_is_stopped(c_animation_channel const *channel);

#endif
