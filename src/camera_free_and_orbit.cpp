// @flags /O2 /arch:SSE /Gr
/* The camera director (camera_director_and_spectator.cpp) has two cameras. Start at camera_free_on_update
   for the camera that flies freely or moves with an object. Start at camera_orbit_on_update for the camera
   that orbits the point a local player looks from. Each update turns the frame's input into a command
   for the camera observer, which moves the view.
   The game never selects the director's control mode, _camera_control_director (camera_modes.h).
   Even in that mode, camera_modes_update leaves movement, look and zoom input at zero. The cameras
   can still move with the player or a reference object. */
#include "camera_modes.h"
#include "camera_command.h"
#include "projection_storage.h"

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>
#include "camera_free_and_orbit.h"
#include "view_limits.h"
#include "player_control_view.h"
#include "vector_angle_and_perpendicular.h"
#include "object_queries.h"
#include "camera_observer_motion.h"
#include "camera_scripting_view.h"
#include "matrix_products.h"
#include "camera_director_and_spectator.h"

// Converts the free or orbit camera angles to a direction in world space.
PRIVATE __forceinline void camera_director_get_forward(s_camera_director_state const *state, vector3f *direction)
{
#if GAME_BUILD
	double cosine = cos(state->pitch); /* kept as a double, as the original's float unit does not round it */
	direction->i = (real)(cos(state->yaw) * cosine);
	direction->j = (real)(sin(state->yaw) * cosine);
#else
	real cosine = (real)cos(state->pitch);
	direction->i = (real)cos(state->yaw) * cosine;
	direction->j = (real)sin(state->yaw) * cosine;
#endif
	direction->k = (real)sin(state->pitch);
}

/* The orbit camera stays at least 0.6 units away and limits pitch to 72 degrees up or down.
   Each update subtracts a third of the zoom input from the distance. */
#define k_orbit_minimum_distance 0.6f
#define k_orbit_maximum_pitch 1.2566371f
#define k_orbit_zoom_scale (1.f / 3.f)
#define k_orbit_blend_seconds 0.5f

/* The free camera stops just short of vertical, where its yaw would lose its meaning. */
#define k_free_maximum_pitch 1.5676549f
#define k_free_blend_seconds 0.3f

// Orbits the player's eye or, for some driving seats, the vehicle's center of mass. Active look input blocks controls:
// player_control_build_action drops all input but the confirm button.
// @retail 0x23d790
void __stdcall camera_orbit_on_update(void *state, void *input, void *output)
{
	s_player_control_camera camera;
	s_camera_update_input *controls = (s_camera_update_input *)input;
	s_camera_director_state *orbit = (s_camera_director_state *)state;
	s_observer_command *command = (s_observer_command *)output;
	player_control_get_camera(controls->local_player_index, &camera);
	// Without a unit this copies an unwritten position, as in the original.
	command->position = camera.position;
	if (controls->is_active)
	{
		orbit->yaw += controls->yaw;
		real pitch = orbit->pitch + controls->pitch;
		orbit->pitch = pitch < -k_orbit_maximum_pitch ? -k_orbit_maximum_pitch : pitch > k_orbit_maximum_pitch ?
			k_orbit_maximum_pitch : pitch;
		g_camera_modes.entries[controls->local_player_index].blocks_input = true;
	}
	real distance = orbit->distance - controls->zoom * k_orbit_zoom_scale;
	orbit->distance = distance > k_orbit_minimum_distance ? distance : k_orbit_minimum_distance;
	if (camera.unit_index != NONE)
	{
		camera_director_get_forward(orbit, &command->forward);
		vector3f_get_up_for_forward(&command->forward, &command->up);
		object_root_read_velocities(camera.unit_index, &command->velocity, 0);
		command->flags = k_camera_command_sets_view_flag;
	}
	command->offset = *g_real_math_zero_vector3d;
	command->distance = orbit->distance;
	command->field_of_view = g_camera_default_fov;
	command->timer = k_orbit_blend_seconds;
	camera_command_make_valid(command);
}

// User zero shares the position at the start of the director state with the free camera.
point3f *g_camera_director_primary_state;

/* The object that the free camera moves along with (NONE for none) and the camera's position in the space of that
   object */
long g_camera_free_reference_object = NONE;
point3f g_camera_free_object_offset;

byte g_camera_free_roll_enabled;
real g_camera_free_speed = 1.f;

// Turns and moves the free camera. Movement follows yaw alone, even when the look input is inactive. With a
// reference object the camera keeps its offset in that object's coordinates. While
// g_camera_free_snap_frames_remaining lasts, the view jumps to the camera without a blend.
// @retail 0x23d260
void __stdcall camera_free_on_update(void *state, void *input, void *output)
{
	s_camera_director_state *camera = (s_camera_director_state *)state;
	s_camera_update_input *controls = (s_camera_update_input *)input;
	s_observer_command *command = (s_observer_command *)output;
	if (controls->is_active)
	{
		camera->yaw += controls->yaw;
		real pitch = camera->pitch + controls->pitch;
		camera->pitch = pitch < -k_free_maximum_pitch ? -k_free_maximum_pitch : pitch > k_free_maximum_pitch ?
			k_free_maximum_pitch : pitch;
		if (g_camera_free_roll_enabled)
			camera->roll += controls->roll;
		else
			camera->roll = 0.f;
	}

	/* Build an unrolled up vector perpendicular to the view, then rotate it about forward by the roll. */
	command->timer = k_free_blend_seconds;
	camera_director_get_forward(camera, &command->forward);
	vector3f *forward = &command->forward;
	vector3f side;
	side.k = 0.f;
	side.i = forward->j;
	side.j = -forward->i;
	if (normalize3d(&side) == 0.f)
	{
		side.i = 1.f;
		side.j = side.k = 0.f;
	}
	cross3f_staged(&side, forward, &command->up);
	{
		vector3f const *axis = &command->forward;
		vector3f *up = &command->up;
		real sine = (real)sin(camera->roll);
		real cosine = (real)cos(camera->roll);
		real axis_k = axis->k;
		real projection = axis->i * up->i;
		projection += axis->j * up->j;
		projection += axis_k * up->k;
		projection *= 1.f - cosine;
		real cross_i = axis->k * up->j - up->k * axis->j;
		real cross_j = axis->i * up->k - axis->k * up->i;
		real cross_k = axis->j * up->i - axis->i * up->j;
		real rotated_i = axis->i * projection;
		rotated_i += cosine * up->i;
		rotated_i -= cross_i * sine;
		up->i = rotated_i;
		real rotated_j = axis->j * projection;
		rotated_j += cosine * up->j;
		rotated_j -= cross_j * sine;
		up->j = rotated_j;
		real rotated_k = axis->k * projection;
		rotated_k += cosine * up->k;
		rotated_k -= cross_k * sine;
		up->k = rotated_k;
	}

	/* The movement, in the world or along with the reference object. */
	vector3f movement;
	real yaw_cosine = (real)cos(camera->yaw);
	real yaw_sine = (real)sin(camera->yaw);
	movement.i = (real)(yaw_cosine * controls->move_forward - yaw_sine * controls->move_left);
	movement.j = (real)(yaw_sine * controls->move_forward + yaw_cosine * controls->move_left);
	movement.k = controls->move_up;
	point3f position;
	if (g_camera_free_reference_object != NONE)
	{
		transform4x3f matrix;
		object_get_root_matrix(g_camera_free_reference_object, &matrix);
		real x = movement.i;
		real y = movement.j;
		real z = movement.k;
		if (matrix.scale != 1.f)
		{
			real inverse = 1.f / matrix.scale;
			x = inverse * x;
			y = inverse * y;
			z = inverse * z;
		}
		vector3f local;
		local.i = matrix.forward.k * z + matrix.forward.j * y + matrix.forward.i * x;
		local.j = matrix.left.k * z + matrix.left.j * y + matrix.left.i * x;
		local.k = matrix.up.k * z + matrix.up.j * y + matrix.up.i * x;
		real speed = g_camera_free_speed;
		g_camera_free_object_offset.x += speed * local.i;
		g_camera_free_object_offset.y += speed * local.j;
		g_camera_free_object_offset.z += speed * local.k;

		/* The movement was in object space. Bring the updated camera position back into world space. */
		x = g_camera_free_object_offset.x;
		y = g_camera_free_object_offset.y;
		z = g_camera_free_object_offset.z;
		if (matrix.scale != 1.f)
		{
			x = matrix.scale * g_camera_free_object_offset.x;
			y = matrix.scale * g_camera_free_object_offset.y;
			z = matrix.scale * g_camera_free_object_offset.z;
		}
		position.x = matrix.up.i * z + matrix.left.i * y + matrix.forward.i * x + matrix.position.x;
		position.y = matrix.up.j * z + matrix.left.j * y + matrix.forward.j * x + matrix.position.y;
		position.z = matrix.up.k * z + matrix.left.k * y + matrix.forward.k * x + matrix.position.z;
	}
	else
	{
		real speed = g_camera_free_speed;
		position.x = speed * movement.i + camera->position.x;
		position.y = speed * movement.j + camera->position.y;
		position.z = speed * movement.k + camera->position.z;
	}

	camera->position = position;
	command->position = position;
	command->offset = *g_real_math_zero_vector3d;
	command->distance = 0.f;
	command->field_of_view = g_camera_default_fov;
	command->flags = k_camera_command_sets_view_flag;
	if (g_camera_free_snap_frames_remaining > 0)
	{
		command->timer = 0.f;
		command->flags = k_camera_command_sets_view_flag | k_camera_command_resets_blend_flag;
		g_camera_free_snap_frames_remaining--;
	}
	camera_command_make_valid(command);
}

/* Attaches the free camera to an object, or detaches it with NONE. Stores user zero's camera position in
   the object's space. Before that camera is set up, only the object index changes. */
// @retail 0x23d030
void camera_free_set_reference_object(long object_index)
{
	point3f *point = g_camera_director_primary_state;

	g_camera_free_reference_object = object_index;
	if (point)
	{
		transform4x3f matrix;

		object_get_root_matrix(object_index, &matrix);
		if (object_index != NONE)
		{
			matrix4x3_unapply_point(&matrix, point, &g_camera_free_object_offset);
		}
		else
		{
			g_camera_free_object_offset = *g_real_math_origin3d;
		}
	}
}
