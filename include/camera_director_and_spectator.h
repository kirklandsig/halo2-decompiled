/* Two cameras: the director, which flies freely, circles the player or follows a script, and the
   spectator, which watches a dead player or somebody else. */

#ifndef CAMERA_DIRECTOR_AND_SPECTATOR_H
#define CAMERA_DIRECTOR_AND_SPECTATOR_H

#include "base_definitions.h"

struct s_view_state;
struct s_observer_command;
struct s_observer_state;
struct transform4x3f;
union point3f;

/* Starts the director at the place where it was last or, the first time, at the first start location of
   the scenario. */
void __fastcall camera_director_initialize(s_view_state *state, long temporary);

/* With scripting enabled and input byte 4 clear, the director copies camera 0 after the script runs. */
void __stdcall camera_director_on_update(void *state, void *input, s_observer_command *command);

/* Starts at the local camera and aims 27 to 63 degrees down, with a desired distance of 2 to 6 units. */
void __fastcall camera_spectator_initialize(s_observer_state *observer, long local_index, long target);

/* Starts a move half a unit from the target. */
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

/* Draws one sprite. a is its position, b its direction, c its size and d its rotation. e is the blend
   between two frames of the animation, whose texture coordinates are f and h, and g is the offset and
   size of the quad. */
void __fastcall effect_sprite_draw_quad(
	point3f *a, point3f *b, real c, real d, dword color, real e, real *f, real *h, real *g);

extern byte g_camera_free_snap_frames_remaining;
extern byte g_effect_sprite_constants_stale;
extern byte g_particle_sprite_pass_active;

#endif
