#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "animation_state.h"
// @flags /O2 /arch:SSE /Gr

struct s_anim_data;
struct s_index_pair;
extern bool g_animation_movement_blend_enabled;
bool animation_channel_has_animation(s_index_pair const *arg_0);
void c_animation_channel_data_get(c_animation_channel const *arg_0, s_animation_data *arg_1);
void animation_compute_average_movement(s_anim_data *arg_1, vector3f *arg_0, real *arg_2);
bool __stdcall animation_blend_by_speed(s_animation_state *arg_0, long arg_1, vector3f const *arg_2);

PRIVATE __forceinline void animation_get_average_motion(s_anim_data *arg_0, vector3f *arg_1, real *arg_2)
{
 animation_compute_average_movement(arg_0, arg_1, arg_2);
}

// Scales the base motion by the strength of the movement input and uses it to blend two animations.
// @retail 0x1cdb00
bool __stdcall animation_blend_by_input(s_animation_state *arg_0, long arg_1, vector3f const *arg_2)
{
 (void)&arg_1; (void)&arg_2;
 bool local_0 = false;
 if ((arg_1 == NONE || !(((byte *)havok_object_get(arg_1))[0xb3] > 0)) && !(arg_0->transition_flags & 1))
 {
  c_animation_channel *local_1 = &arg_0->channels[0];
  c_animation_channel *local_2;
  s_animation *local_3;
  if (g_animation_movement_blend_enabled && local_1->graph_tag_index != NONE && local_1->animation_id.index != NONE &&
   (local_3 = local_1->animation_channel_get_clip()) != NULL && local_3->frame_info_type &&
   animation_channel_has_animation((s_index_pair const *)(local_2 = &arg_0->channels[1])) &&
   local_2->animation_channel_get_clip() && local_2->animation_channel_get_clip()->frame_count > 0)
  {
   s_animation_data local_4;
   vector3f local_5;
   real local_6;
   c_animation_channel_data_get(local_1, &local_4);
   animation_get_average_motion((s_anim_data *)&local_4, &local_5, &local_6);
   real local_7 = arg_2->i * arg_2->i + arg_2->j * arg_2->j + arg_2->k * arg_2->k;
   if (local_7 > 0.0f)
   {
    real local_11 = local_7;
    *(long *)&local_11 = (*(long *)&local_11 >> 1) + 0x1fc00000;
    real local_8 = local_11;
    if (local_8 < 0.0f) local_8 = 0.0f;
    else if (local_8 > 1.0f) local_8 = 1.0f;
    real local_9 = (real)g_game_time_globals->ticks_per_second * local_8;
    vector3f local_10;
    local_10.i = local_5.i * local_9;
    local_10.j = local_5.j * local_9;
    local_10.k = local_5.k * local_9;
    local_0 = animation_blend_by_speed(arg_0, arg_1, &local_10);
   }
  }
  if (!local_0) arg_0->movement_blend = 0.0f;
 }
 return local_0;
}
