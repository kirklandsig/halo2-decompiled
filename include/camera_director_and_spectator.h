/* Two cameras: the director, which flies freely, circles the player or follows a script, and the
   spectator, which watches a dead player or somebody else. */

#ifndef CAMERA_DIRECTOR_AND_SPECTATOR_H
#define CAMERA_DIRECTOR_AND_SPECTATOR_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_camera_director_state;
struct s_observer_command;

/* The state of the spectator camera. fall_ticks counts the camera's updates while the target falls. When it has
   fallen for long enough, fall_position takes the place of the camera, which stays there. */
struct s_camera_spectator_state
{
	point3f position; /* where it looks when there is nothing to watch */
	point3f fall_position;
	real yaw;
	real pitch;
	real distance;
	real field_of_view;
	real blend_seconds;  /* left of the move to a new target */
	long player_index;   /* who watches */
	long target_player_index;
	long target_unit_index; /* or a piece of scenery */
	real target_seconds; /* left until the next target */
	byte fall_ticks;
	char local_index;
};
struct transform4x3f;

/* Starts the director at the place where it was last or, the first time, at the first start location of
   the scenario. */
void __fastcall camera_director_initialize(s_camera_director_state *state, long local_user_index);

/* Runs the director's camera. While a script has the camera and the player gives no input, the director copies the
   first user's view after the script has run. */
void __stdcall camera_director_on_update(void *state, void *input, s_observer_command *command);

/* Starts at the local camera and aims 27 to 63 degrees down, with a desired distance of 2 to 6 units. A value other
   than NONE keeps the spectator on its target. */
void __fastcall camera_spectator_initialize(s_camera_spectator_state *spectator, long local_index, long suppress_auto_advance);

/* Shows a target from a distance and moves on to the next one after a while. */
void __stdcall camera_spectator_on_update(void *state, void *input, s_observer_command *output);

/* Tells whether a button is held down on any of the four gamepads. */
bool __fastcall input_is_button_down(long index);

/* Refreshes the sprite vertex shader constants when marked stale. */
void __fastcall effect_sprite_upload_shader_constants(void);

/* Sets the vertex inputs that the attributes of sprites and beams go to. */
void __fastcall effect_sprite_set_attribute_slots(void);

/* Sets up one shader pass of a particle tag for drawing its sprites, with the matrix that places them.
   Returns false when the pass has no vertex shader for the variant. */
bool __fastcall particle_sprite_bind_shader_pass(
	long tag, transform4x3f const *matrix, long variant, long stage, long pass);

/* The four corners share the sprite attributes and blend between two sets of texture coordinates. */
void __fastcall effect_sprite_draw_quad(
	point3f *position, point3f *direction, real size, real angle, dword color, real frame_blend, real *primary_texture_bounds, real *secondary_texture_bounds, real *quad_bounds);

extern byte g_camera_free_snap_frames_remaining;
extern byte g_effect_sprite_constants_stale;
extern byte g_particle_sprite_pass_active;

#endif
