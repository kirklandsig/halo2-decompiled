/* Test whether a clip is assigned to a channel or to an object's base animation.
   Paused channels keep their clips. */

#ifndef ANIMATION_CHANNEL_STATE_H
#define ANIMATION_CHANNEL_STATE_H

/* The callers pass a c_animation_channel as an s_index_pair and an s_animation_state as an s_index_triple. */
struct s_index_pair;
struct s_index_triple;

/* A channel needs both a graph and an animation within that graph. */
bool __fastcall animation_channel_has_animation(const s_index_pair *channel);

/* Only the first channel supplies the base animation. The state also needs its own graph. */
bool __fastcall animation_state_has_animation(const s_index_triple *state);

#endif
