/* The test whether an animation channel has stopped playing. */

#ifndef ANIMATION_CHANNEL_STATUS_H
#define ANIMATION_CHANNEL_STATUS_H

class c_animation_channel;

/* Returns true if bit 0 of flags is clear, or if status_flags marks the channel as stopped (bit 0) or the
   animation as ended (bit 3). */
bool __fastcall animation_channel_is_stopped(c_animation_channel const *channel);

#endif
