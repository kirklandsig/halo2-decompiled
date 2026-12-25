// @flags /O2 /arch:SSE /Gr
/* The two cameras of the camera director (camera_director_and_spectator.cpp): one flies freely, alone or
   along with an object, the other orbits the point that a local player looks from. Each update turns the
   input of the frame into a command for the camera observer. */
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

/* What player_control_get_camera tells: what a local player looks from. */
struct s_player_control_camera
{
	long unit_index;
	short seat_index;
	byte unknown06[2];
	void *camera;
	point3f position;
};

/* The state of either camera: the free camera's position or the orbit camera's distance, then the view angles
   in radians. */
struct s_camera_director_state
{
	union
	{
		point3f position;
		struct
		{
			real unknown00;
			real distance;
			real unknown08;
		};
	};
	real yaw;
	real pitch;
	real roll;
};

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

/* The orbit camera stays this far away at least and turns no further up or down than 72 degrees, in radians.
   A second of full zoom input moves it by a third of a unit. */
#define k_orbit_minimum_distance 0.6f
#define k_orbit_maximum_pitch 1.2566371f
#define k_orbit_zoom_scale (1.f / 3.f)
#define k_orbit_blend_seconds 0.5f

/* The free camera stops just short of vertical, where its yaw would lose its meaning. */
#define k_free_maximum_pitch 1.56765485f
#define k_free_blend_seconds 0.3f

// Orbits the player's viewpoint. While the look input is active, the player's own controls are blocked:
// player_control_build_action drops all input but the confirm button.
// @retail 0x23d790
void __stdcall camera_orbit_on_update(void *state, void *input, void *output)
{
	s_player_control_camera camera;
	s_camera_update_input *controls = (s_camera_update_input *)input;
	s_camera_director_state *values = (s_camera_director_state *)state;
	s_observer_command *command = (s_observer_command *)output;
	player_control_get_camera(controls->local_player_index, &camera);
	command->position = camera.position;
	if (controls->is_active)
	{
		values->yaw += controls->yaw;
		real pitch = values->pitch + controls->pitch;
		values->pitch = pitch < -k_orbit_maximum_pitch ? -k_orbit_maximum_pitch : pitch > k_orbit_maximum_pitch ? k_orbit_maximum_pitch : pitch;
		((byte *)g_camera_modes.entries)[controls->local_player_index * sizeof(s_camera_mode_state) + k_camera_mode_blocks_input_offset] = 1;
	}
	real distance = values->distance - controls->zoom * k_orbit_zoom_scale;
	values->distance = distance > k_orbit_minimum_distance ? distance : k_orbit_minimum_distance;
	if (camera.unit_index != NONE)
	{
		camera_director_get_forward(values, &command->forward);
		vector3f_get_up_for_forward(&command->forward, &command->up);
		object_root_read_velocities(camera.unit_index, &command->velocity, 0);
		command->flags = k_camera_command_sets_view_flag;
	}
	command->offset = *g_real_math_zero_vector3d;
	command->distance = values->distance;
	command->field_of_view = g_camera_default_fov;
	command->timer = k_orbit_blend_seconds;
	camera_command_make_valid(command);
}

/* The position in the director's camera state (NULL before there is one), the object that the free camera
   moves along with (NONE for none) and the camera's position in the space of that object. */
point3f *g_camera_director_primary_state;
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
		camera->pitch = pitch < -k_free_maximum_pitch ? -k_free_maximum_pitch : pitch > k_free_maximum_pitch ? k_free_maximum_pitch : pitch;
		if (g_camera_free_roll_enabled)
			camera->roll += controls->roll;
		else
			camera->roll = 0.f;
	}

	/* The axes of the view: the up vector stands straight, then turns about the forward vector by the roll. */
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
		vector3f *v = &command->up;
		real sine = (real)sin(camera->roll);
		real cosine = (real)cos(camera->roll);
		real axis_k = axis->k;
		real projection = axis->i * v->i;
		projection += axis->j * v->j;
		projection += axis_k * v->k;
		projection *= 1.f - cosine;
		real cross_i = axis->k * v->j - v->k * axis->j;
		real cross_j = axis->i * v->k - axis->k * v->i;
		real cross_k = axis->j * v->i - axis->i * v->j;
		real rotated_i = axis->i * projection;
		rotated_i += cosine * v->i;
		rotated_i -= cross_i * sine;
		v->i = rotated_i;
		real rotated_j = axis->j * projection;
		rotated_j += cosine * v->j;
		rotated_j -= cross_j * sine;
		v->j = rotated_j;
		real rotated_k = axis->k * projection;
		rotated_k += cosine * v->k;
		rotated_k -= cross_k * sine;
		v->k = rotated_k;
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
		command->flags = k_camera_command_sets_view_flag | k_camera_command_cuts_flag;
		g_camera_free_snap_frames_remaining--;
	}
	camera_command_make_valid(command);
}

/* Attaches the free camera to an object, or detaches it with NONE. The camera's present position is stored in
   the space of the object, so the view stays where it is. */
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
