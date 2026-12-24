// @flags /O2 /arch:SSE /Gr
/* How an object takes over a position, axes and velocities that came over the network, in the way that
   simulation_object_choose_correction chose: put there at once, or steered there by its velocities. */

#include "base_definitions.h"
#include "globals.h"

bool biped_is_moving_freely(long index);
transform4x3f *object_compute_world_transform(long index, transform4x3f *matrix);
void object_root_read_velocities(long index, vector3f *linear, vector3f *angular);
void object_steer_towards_placement(long index, point3f const *position, vector3f const *forward, vector3f const *up,
	vector3f const *linear, vector3f const *angular, vector3f *linear_result, vector3f *angular_result);
void vehicle_discount_correction(long index, point3f const *previous_position, vector3f const *velocity);
void __stdcall object_change_velocities_and_wake(long index, vector3f const *linear, vector3f const *angular);
void simulation_object_move_at_once(long index, point3f const *position, vector3f const *forward,
	vector3f const *up, vector3f const *linear, vector3f const *angular);

point3f *object_get_world_position(long index, point3f *result);
bool havok_shape_has_contact(transform4x3f const *matrix, void *shape, long excluded_component, long filter);

class c_part;
struct s_pair_element;
struct s_single_element;
struct s_part_table
{
	byte unknown00[0x20];
	long pair_a_count;
	s_pair_element *pairs_a;
	long single_count;
	s_single_element *singles;
	long pair_b_count;
	s_pair_element *pairs_b;
	void construct_shapes();
	c_part *get_shape(long index);
};

class c_z_shape_view
{
public:
	virtual void v0() = 0;
	virtual void v1() = 0;
	virtual void v2() = 0;
	virtual void v3() = 0;
	virtual void v4() = 0;
	virtual long v5() = 0;
};

#include "counted_reference_objects.h"

extern real g_havok_contact_margin;

// Corrects the motion of an object. selection comes from simulation_object_choose_correction, called with
// the same mode: 0 does nothing, 1 moves the object at once, 2 changes its velocities so that it gets there
// by itself. A biped that moves freely is not steered. In mode 2, the motion that a player's machine sends,
// a velocity counts only if it differs enough: the square of the difference must be over 0.06 (linear) or
// 0.01 (angular). Any of the pointers may be null, and the object then keeps what it has.
// @retail 0xaa260
void simulation_object_correct_motion(long selection, long object_index, vector3f const *linear, long mode,
	point3f const *position, vector3f const *forward, vector3f const *up, vector3f const *angular)
{
	switch (selection)
	{
	case 1:
		simulation_object_move_at_once(object_index, position, forward, up, linear, angular);
		break;
	case 2:
		{
			bool change_linear = linear != NULL;
			bool change_angular = angular != NULL;
			if (!biped_is_moving_freely(object_index) && (change_linear || change_angular))
			{
				transform4x3f current;
				object_compute_world_transform(object_index, &current);
				point3f steering_target = position ? *position : current.position;
				vector3f target_heading = forward ? *forward : current.forward;
				vector3f target_vertical_axis = up ? *up : current.up;
				vector3f desired_linear, desired_angular;
				object_root_read_velocities(object_index, &desired_linear, &desired_angular);
				if (change_linear)
				{
					vector3f difference;
					difference.i = linear->i - desired_linear.i;
					difference.j = linear->j - desired_linear.j;
					difference.k = linear->k - desired_linear.k;
					if (mode == 2 && !(difference.j * difference.j +
						(difference.i * difference.i + difference.k * difference.k) > 0.06f))
						change_linear = false;
					else desired_linear = *linear;
				}
				if (change_angular)
				{
					vector3f difference;
					difference.i = angular->i - desired_angular.i;
					difference.j = angular->j - desired_angular.j;
					difference.k = angular->k - desired_angular.k;
					if (mode == 2 && !(difference.k * difference.k + difference.j * difference.j +
						difference.i * difference.i > 0.01f))
						change_angular = false;
					else desired_angular = *angular;
				}
				vector3f adjusted_linear, adjusted_angular;
				object_steer_towards_placement(object_index, &steering_target, &target_heading, &target_vertical_axis,
					&desired_linear, &desired_angular, &adjusted_linear, &adjusted_angular);
				if (!change_linear && !change_angular)
					return;
				if (change_linear)
					vehicle_discount_correction(object_index, NULL, &adjusted_linear);
				object_change_velocities_and_wake(object_index, change_linear ? &adjusted_linear : NULL,
					change_angular ? &adjusted_angular : NULL);
			}
		}
		break;
	}
}

bool simulation_unit_is_local_on_client(long object_index, long flag);
struct s_location;
void simulation_object_smooth_from_position(long object_index, vector3f const *position);
void simulation_object_smooth_from_orientation(long object_index, vector3f const *up, vector3f const *forward);
void simulation_object_clear_smoothing(long object_index);
void object_set_position_and_axes(long object_index, point3f const *position, vector3f const *forward,
    vector3f const *up, s_location const *location, bool unknown);

// Moves an object at once to a received motion. A biped that moves by less than 1 unit is shown on its way
// from the old place to the new one, unless it is attached to something or a player of this client controls
// it. Any of the pointers may be null.
// @retail 0xaab40
void simulation_object_move_at_once(long object_index, point3f const *position, vector3f const *forward,
    vector3f const *up, vector3f const *linear, vector3f const *angular)
{
    bool update = true;
    byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    if (position)
    {
        bool type_zero = g_object_headers->data[(object_index & 0xffff) * 12 + 3] == 0;
        vector3f delta;
        vector3d_from_points3d((point3f *)(object + 0x64), position, &delta);
        bool moved = (real)(delta.j * delta.j) + (real)(delta.k * delta.k) +
            (real)(delta.i * delta.i) > 1.0f;
        bool parent = *(long *)(object + 0x14) != NONE;
        bool flag = simulation_unit_is_local_on_client(object_index, false);
        update = !moved && !parent && !flag && type_zero;
    }
    vehicle_discount_correction(object_index, position, linear);
    if (update)
    {
        if (position)
        {
            byte *current = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
            simulation_object_smooth_from_position(object_index, (vector3f *)(current + 0x64));
        }
        if (forward && up)
        {
            byte *current = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
            simulation_object_smooth_from_orientation(object_index, (vector3f *)(current + 0x70), (vector3f *)(current + 0x7c));
        }
    }
    else simulation_object_clear_smoothing(object_index);
    object_set_position_and_axes(object_index, position, forward, up, NULL, false);
    object_change_velocities_and_wake(object_index, linear, angular);
}
