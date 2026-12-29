/* Test whether a clip is assigned to a channel or to an object's base animation.
   Paused channels keep their clips. */

#ifndef ANIMATION_CHANNEL_STATE_H
#define ANIMATION_CHANNEL_STATE_H

class c_animation_channel;
struct s_animation_state;

/* Return true if the channel's graph tag index and animation index are both different from NONE. */
bool __fastcall animation_channel_has_animation(c_animation_channel const *channel);

/* Returns true if the state has a graph and its first channel has both a graph and a clip.
   Only the first channel supplies the base animation. */
bool __fastcall animation_state_has_animation(s_animation_state const *state);

#endif
