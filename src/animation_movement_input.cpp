// @flags /O2 /arch:SSE /Gr
// The blend between a biped's fast (primary) and slow (secondary) movement animation when it is chosen by how
// far the movement control is pushed. The blend by real speed is animation_blend_by_speed in
// src/animation_state.cpp.

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "animation_state.h"

struct s_anim_data;
struct s_index_pair;
extern bool g_animation_movement_blend_enabled;
bool animation_channel_has_animation(s_index_pair const *pair);
void c_animation_channel_data_get(c_animation_channel const *channel, s_animation_data *data);
void animation_compute_average_movement(s_anim_data *data, vector3f *movement, real *turn);
bool __stdcall animation_blend_by_speed(s_animation_state *state, long object_index, vector3f const *velocity);

// Gives the average movement and turn per frame of an animation.
PRIVATE __forceinline void animation_get_average_motion(s_anim_data *data, vector3f *movement, real *turn)
{
 animation_compute_average_movement(data, movement, turn);
}

// Takes the average movement of the primary animation, scales it by the length of the control vector (at most
// 1) and blends toward the secondary animation as if the object moved at that velocity. Returns whether it
// blended; if it could not, the blend goes back to the primary animation. An object whose awake countdown
// (the byte at 0xb3) still runs, or a state with transition flag 1, keeps its blend and returns false.
// @retail 0x1cdb00
bool __stdcall animation_blend_by_input(s_animation_state *state, long object_index, vector3f const *control)
{
 // Written this way to match the original's code.
 (void)&object_index; (void)&control;
 bool is_blended = false;
 if ((object_index == NONE || !(((byte *)havok_object_get(object_index))[0xb3] > 0)) && !(state->transition_flags & 1))
 {
  c_animation_channel *primary = &state->channels[0];
  c_animation_channel *secondary;
  s_animation *animation;
  if (g_animation_movement_blend_enabled && primary->graph_tag_index != NONE && primary->animation_id.index != NONE &&
   (animation = primary->animation_channel_get_clip()) != NULL && animation->frame_info_type &&
   animation_channel_has_animation((s_index_pair const *)(secondary = &state->channels[1])) &&
   secondary->animation_channel_get_clip() && secondary->animation_channel_get_clip()->frame_count > 0)
  {
   s_animation_data animation_data;
   vector3f average_movement;
   real average_turn;
   c_animation_channel_data_get(primary, &animation_data);
   animation_get_average_motion((s_anim_data *)&animation_data, &average_movement, &average_turn);
   real control_length_squared = control->i * control->i + control->j * control->j + control->k * control->k;
   if (control_length_squared > 0.0f)
   {
    // Halving the bits of the number gives an approximate square root.
    real approximate_length = control_length_squared;
    *(long *)&approximate_length = (*(long *)&approximate_length >> 1) + 0x1fc00000;
    real strength = approximate_length;
    if (strength < 0.0f) strength = 0.0f;
    else if (strength > 1.0f) strength = 1.0f;
    // The average is per frame. Ticks per second stand in for the frame rate here, while
    // animation_blend_by_speed always counts 30 frames per second.
    real velocity_scale = (real)g_game_time_globals->ticks_per_second * strength;
    vector3f velocity;
    velocity.i = average_movement.i * velocity_scale;
    velocity.j = average_movement.j * velocity_scale;
    velocity.k = average_movement.k * velocity_scale;
    is_blended = animation_blend_by_speed(state, object_index, &velocity);
   }
  }
  if (!is_blended) state->movement_blend = 0.0f;
 }
 return is_blended;
}
