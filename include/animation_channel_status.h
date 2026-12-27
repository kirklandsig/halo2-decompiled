/* Tests whether an animation channel is stopped. A channel can keep its animation even while playback is stopped. */

#ifndef ANIMATION_CHANNEL_STATUS_H
#define ANIMATION_CHANNEL_STATUS_H

class c_animation_channel;

/* True if playback is disabled, paused or ended. A start delay, a zero rate or an impending end
   alone does not count as stopped. */
bool __fastcall animation_channel_is_stopped(c_animation_channel const *channel);

#endif
