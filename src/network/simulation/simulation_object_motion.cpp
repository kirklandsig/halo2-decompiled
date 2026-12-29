// @flags /O2 /arch:SSE /Gr
// Applies network corrections to an object's motion. Steering adjusts velocities through physics.
// An immediate move can smooth the visible change by saving the old pose before the move.

#include "base_definitions.h"
#include "layout_checks.h"
#include "object_datum.h"
#include "globals.h"
#include "simulation_object_motion.h"
#include "simulation_objects.h"
#include "object_transforms.h"
#include "object_queries.h"
#include "simulation_player_control_encoding.h"
#include "object_velocity_change.h"
#include "simulation_object_correction_choice.h"
#include "object_kinds.h"

// The header of an object and the object itself, both as bytes. Byte addressing keeps the pose reads separate to match
// the original's code.
#define OBJECT_HEADER_BYTES(index) (g_object_headers->data + ((index) & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum))
#define OBJECT_BYTES(index) (*(byte **)(OBJECT_HEADER_BYTES(index) + (long)offsetof(s_object_header_datum, object)))

// Squares of limits. While steering, a velocity reported by the controlling player counts only if it differs from the
// current one by more than the first limit (linear, world units per second) or the second (angular, radians per
// second). The third is the longest move in world units that can be smoothed.
#define k_linear_change_squared 0.06f
#define k_angular_change_squared 0.01f
#define k_smoothing_distance_squared 1.0f

void simulation_object_move_at_once(long index, point3f const *position, vector3f const *forward,
	vector3f const *up, vector3f const *linear, vector3f const *angular);

// Applies the correction chosen by simulation_object_choose_correction, moving the object at once,
// steering it or leaving it alone. Steering needs at least one velocity. A biped for which
// biped_skips_steering returns true skips steering but can move at once.
// @retail 0xaa260
void simulation_object_correct_motion(long selection, long object_index, vector3f const *linear, long motion_source,
	point3f const *position, vector3f const *forward, vector3f const *up, vector3f const *angular)
{
	switch (selection)
	{
	case _correction_move_at_once:
		simulation_object_move_at_once(object_index, position, forward, up, linear, angular);
		break;
	case _correction_steer:
		{
			bool change_linear = linear != NULL;
			bool change_angular = angular != NULL;
			if (!biped_skips_steering(object_index) && (change_linear || change_angular))
			{
				// Fill gaps in the target pose and velocities from the current object.
				transform4x3f current;
				object_compute_world_transform(object_index, &current);
				point3f steering_target = position ? *position : current.position;
				vector3f target_heading = forward ? *forward : current.forward;
				vector3f target_vertical_axis = up ? *up : current.up;
				vector3f desired_linear, desired_angular;
				object_root_read_velocities(object_index, &desired_linear, &desired_angular);

				// Ignore small velocity changes reported by the controlling player.
				if (change_linear)
				{
					vector3f difference;
					difference.i = linear->i - desired_linear.i;
					difference.j = linear->j - desired_linear.j;
					difference.k = linear->k - desired_linear.k;
					if (motion_source == _motion_from_controlling_player && !(difference.j * difference.j +
						(difference.i * difference.i + difference.k * difference.k) > k_linear_change_squared))
						change_linear = false;
					else
						desired_linear = *linear;
				}
				if (change_angular)
				{
					vector3f difference;
					difference.i = angular->i - desired_angular.i;
					difference.j = angular->j - desired_angular.j;
					difference.k = angular->k - desired_angular.k;
					if (motion_source == _motion_from_controlling_player &&
						!(difference.k * difference.k + difference.j * difference.j +
							difference.i * difference.i > k_angular_change_squared))
						change_angular = false;
					else
						desired_angular = *angular;
				}

				// Steer with both velocities, then apply only the changes that passed the tests.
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

// Applies the supplied motion at once. A supplied forward requires up. A rejected position can mark the
// object for deletion. Smoothing shows the object on its way from the old pose to the new one. A position
// correction is smoothed only for a biped that has no parent, moves at most one world unit and is not
// controlled by a local player on a client. Any other position correction clears smoothing.
// Without a position, both axes can start smoothing a turn.
// @retail 0xaab40
void simulation_object_move_at_once(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, vector3f const *linear, vector3f const *angular)
{
	bool smooth = true;
	s_object_common_datum *object = (s_object_common_datum *)OBJECT_BYTES(object_index);
	if (position)
	{
		// The byte offset used for the pose reads also locates the header. Array indexing changes the code.
		bool is_biped = ((s_object_header_datum *)OBJECT_HEADER_BYTES(object_index))->type == _object_kind_biped;
		vector3f delta;
		vector3d_from_points3d(&object->position, position, &delta);
		bool beyond_smoothing_distance = (real)(delta.j * delta.j) + (real)(delta.k * delta.k) +
			(real)(delta.i * delta.i) > k_smoothing_distance_squared;
		bool has_parent = object->parent_index != NONE;
		bool locally_controlled = simulation_unit_is_local_on_client(object_index, _control_fallback_driver);
		smooth = !beyond_smoothing_distance && !has_parent && !locally_controlled && is_biped;
	}

	vehicle_discount_correction(object_index, position, linear);

	// Save the old pose for display before changing the object's actual position and axes.
	if (smooth)
	{
		if (position)
		{
			byte *current = OBJECT_BYTES(object_index);
			simulation_object_smooth_from_position(object_index,
				(vector3f *)(current + (long)offsetof(s_object_common_datum, position)));
		}
		if (forward && up)
		{
			byte *current = OBJECT_BYTES(object_index);
			simulation_object_smooth_from_orientation(object_index,
				(vector3f *)(current + (long)offsetof(s_object_common_datum, forward)),
				(vector3f *)(current + (long)offsetof(s_object_common_datum, up)));
		}
	}
	else
		simulation_object_clear_smoothing(object_index);
	object_set_position_and_axes(object_index, position, forward, up, NULL, false);
	object_change_velocities_and_wake(object_index, linear, angular);
}
