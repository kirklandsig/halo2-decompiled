/* The test whether an animation channel has stopped playing. */

#ifndef ANIMATION_CHANNEL_STATUS_H
#define ANIMATION_CHANNEL_STATUS_H

class c_animation_channel;

// A disabled, paused or ended channel counts as stopped.
bool __fastcall animation_channel_is_stopped(c_animation_channel const *channel);

#endif
