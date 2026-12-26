/* The director flies or follows a script. The spectator watches a unit after death.
   This file also declares the gamepad button test and the drawing routines for sprites and beams. */

#ifndef CAMERA_DIRECTOR_AND_SPECTATOR_H
#define CAMERA_DIRECTOR_AND_SPECTATOR_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_camera_director_state;
struct s_observer_command;
struct transform4x3f;

/* A local camera keeps this in its mode state. Once the fall timer runs out, the spectator looks at
   the falling unit from the last camera position. */
struct s_camera_spectator_state
{
	point3f position; /* where it looks when there is nothing to watch */
	point3f fall_position; /* Camera position at the end of the fall timer. */
	real yaw; /* Yaw, pitch and field of view are in radians. */
	real pitch;
	real distance; /* Desired distance from the target in world units. */
	real field_of_view;
	real blend_seconds;  /* left of the move to a new target */
	long player_index;   /* who watches */
	long target_player_index; /* NONE when no player was found. */
	long target_unit_index; /* A unit, scenery or NONE. */
	real target_seconds; /* left until the next target */
	byte fall_ticks; /* Camera updates since the biped started falling. */
	char local_index;
};

/* The free camera cuts straight to the new view for this many updates. */
extern byte g_camera_free_snap_frames_remaining;
extern byte g_effect_sprite_constants_stale;
extern byte g_particle_sprite_pass_active;

/* Starts the director at the place where it was last or, the first time, at the first start location of
   the scenario. */
void __fastcall camera_director_initialize(s_camera_director_state *state, long local_user_index);

/* Runs the director's camera. While a script has the camera and the player gives no input, the director copies the
   first user's view after the script has run. */
void __stdcall camera_director_on_update(void *state, void *input, s_observer_command *command);

/* Starts at the local camera and aims 27 to 63 degrees down, with a desired distance of 2 to 6 units. A value other
   than NONE disables the initial timeout. Losing the target still starts a new search. */
void __fastcall camera_spectator_initialize(s_camera_spectator_state *spectator, long local_index,
	long suppress_auto_advance);

/* Watches the target for three seconds, or fifteen in multiplayer. A press of the A button can
   skip ahead after the first second. A missing target prompts an immediate search. */
void __stdcall camera_spectator_on_update(void *state, void *input, s_observer_command *output);

/* Tells whether a button is held down on any of the four gamepads. */
bool __fastcall input_is_button_down(long button_index);

/* Refreshes the sprite vertex shader constants when marked stale. */
void __fastcall effect_sprite_upload_shader_constants(void);

/* Sets the vertex inputs that the attributes of sprites and beams go to. */
void __fastcall effect_sprite_set_attribute_slots(void);

/* Sets up a sprite pass for a particle, particle model or shader tag. The matrix places the sprites.
   Returns false when the pass has no vertex shader for the variant. */
bool __fastcall particle_sprite_bind_shader_pass(
	long tag, transform4x3f const *matrix, long variant, long stage, long pass);

/* Draws four corners with shared attributes and a blend between two texture frames. Each bounds array
   holds four reals. Skips the quad if drawing is disabled or the push buffer has no room. */
void __fastcall effect_sprite_draw_quad(
	point3f *position, point3f *direction, real size, real angle, dword color, real frame_blend,
	real *primary_texture_bounds, real *secondary_texture_bounds, real *quad_bounds);

#endif
