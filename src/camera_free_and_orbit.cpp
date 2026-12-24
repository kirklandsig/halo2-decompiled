// @flags /O2 /arch:SSE /Gr
/* The two cameras of the camera director (camera_director_and_spectator.cpp): one flies freely, alone or
   along with an object, the other orbits the point that a local player looks from. Each update turns the
   input of the frame into a command for the camera observer. */
#include "camera_modes.h"
#include "projection_storage.h"

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>

struct s_player_control_camera
{
	long unit_index;
	short seat_index;
	byte unknown06[2];
	void *camera;
	point3f position;
};

extern real g_camera_default_fov;
void player_control_get_camera(long player_index, s_player_control_camera *camera);
vector3f *vector3f_get_up_for_forward(vector3f const *v, vector3f *out);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
struct s_observer_command;
void camera_command_make_valid(s_observer_command *command);

struct s_camera_director_input
{
	long player_index;
	byte active;
	byte unknown05[7];
	real yaw;
	real pitch;
	byte unknown14[0x24 - 0x14];
	real zoom;
};

struct s_camera_director_command
{
	dword flags;
	point3f position;
	vector3f offset;
	byte unknown1c[8];
	real distance;
	real field_of_view;
	vector3f forward;
	vector3f up;
	vector3f velocity;
	byte unknown50[0x88 - 0x50];
	real timer;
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

// Turns the orbit camera around the point that the player looks from. The pitch stays within 72 degrees of
// level and the distance is never below 0.6. While the look input is active, the byte at +0x56 of the
// player's camera mode entry is set; player_control_build_action then drops all input but the confirm button.
// @retail 0x23d790
void __stdcall camera_orbit_on_update(void *state, void *input, void *output)
{
	s_player_control_camera camera;
	s_camera_director_input *controls = (s_camera_director_input *)input;
	s_camera_director_state *values = (s_camera_director_state *)state;
	s_camera_director_command *command = (s_camera_director_command *)output;
	player_control_get_camera(controls->player_index, &camera);
	command->position = camera.position;
	if (controls->active)
	{
		values->yaw += controls->yaw;
		real pitch = values->pitch + controls->pitch;
		values->pitch = pitch < -1.2566371f ? -1.2566371f : pitch > 1.2566371f ? 1.2566371f : pitch;
		((byte *)g_camera_modes.entries)[controls->player_index * 0x140 + 0x56] = 1;
	}
	real distance = values->distance - controls->zoom * (1.f / 3.f);
	values->distance = distance > 0.6f ? distance : 0.6f;
	if (camera.unit_index != NONE)
	{
		camera_director_get_forward(values, &command->forward);
		vector3f_get_up_for_forward(&command->forward, &command->up);
		object_root_read_velocities(camera.unit_index, &command->velocity, 0);
		command->flags = 1;
	}
	command->offset = *g_real_math_zero_vector3d;
	command->distance = values->distance;
	command->field_of_view = g_camera_default_fov;
	command->timer = 0.5f;
	camera_command_make_valid((s_observer_command *)command);
}

void object_get_root_matrix(long object_index, transform4x3f *matrix);
point3f *matrix4x3_unapply_point(transform4x3f const *matrix, point3f const *point, point3f *out);

/* The position in the director's camera state (NULL before there is one), the object that the free camera
   moves along with (NONE for none) and the camera's position in the space of that object. */
point3f *g_camera_director_primary_state;
long g_camera_free_reference_object = NONE;
point3f g_camera_free_object_offset;

byte g_camera_free_roll_enabled;
real g_camera_free_speed = 1.f;
extern byte g_camera_free_snap_frames_remaining;

// Moves the free camera by the look, roll and movement input. The pitch stays just short of straight up and
// down, and the movement follows the yaw only. With a reference object the position is kept in the space of
// that object. While g_camera_free_snap_frames_remaining lasts, the view jumps to the camera without a blend.
// @retail 0x23d260
void __stdcall camera_free_on_update(void *state, void *input, void *output)
{
	s_camera_director_state *camera = (s_camera_director_state *)state;
	s_camera_director_input *controls = (s_camera_director_input *)input;
	s_camera_director_command *command = (s_camera_director_command *)output;
	if (controls->active)
	{
		camera->yaw += controls->yaw;
		real pitch = camera->pitch + controls->pitch;
		camera->pitch = pitch < -1.56765485f ? -1.56765485f : pitch > 1.56765485f ? 1.56765485f : pitch;
		if (g_camera_free_roll_enabled)
			camera->roll += *(real *)((byte *)input + 0x14);
		else
			camera->roll = 0.f;
	}
	command->timer = 0.3f;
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
	/* turns the up vector about the forward vector by the roll */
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
	vector3f movement;
	real yaw_cosine = (real)cos(camera->yaw);
	real yaw_sine = (real)sin(camera->yaw);
	movement.i = (real)(yaw_cosine * *(real *)((byte *)input + 0x18) - yaw_sine * *(real *)((byte *)input + 0x1c));
	movement.j = (real)(yaw_sine * *(real *)((byte *)input + 0x18) + yaw_cosine * *(real *)((byte *)input + 0x1c));
	movement.k = *(real *)((byte *)input + 0x20);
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
	command->flags = 1;
	if (g_camera_free_snap_frames_remaining > 0)
	{
		command->timer = 0.f;
		command->flags = 9;
		g_camera_free_snap_frames_remaining--;
	}
	camera_command_make_valid((s_observer_command *)command);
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
