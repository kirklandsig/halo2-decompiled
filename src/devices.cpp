// @flags /O2 /arch:SSE /Gr
/* Devices, the objects that are switched on and off and moved (object types 7 to 9: machines, controls and
   light fixtures), and the device groups that drive them. A group is a value from 0 to 1 that a device's
   position or its power moves toward; several devices can share one. Scripts can also play animations on a
   device. */

#include "orientations_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "effects.h"
#include "object_markers.h"
#include "object_iterator.h"
#include "animation_playback_sampling.h"
#include "animation_graph_lookups.h"
#include "animation_state.h"
#include <math.h>

#define DEVICE_TYPE_MASK 0x380

/* A device group (12 bytes, in g_device_groups.groups). desired_value is the value it starts with and is
   reset to. flags: 1 it may change only once, 2 it has changed, 4 it belongs to one device alone. */
struct s_device_group
{
	short identifier;
	word flags;
	real value;
	real desired_value;
};

/* a device group in the scenario; flag 1: it may change only once */
struct s_scenario_device_group
{
	byte unknown00[0x20];
	real initial_value;
	byte flags;
	byte unknown25[3];
};

struct s_scenario_device_groups_view
{
	byte unknown00[0xa0];
	long device_group_count;
	s_scenario_device_group *device_groups;
};

/* The tag of a device. delay_time is how long it waits before it starts to open, in seconds. position_speed
   and power_speed have each other's names, as the fields of s_device do. */
struct s_device_definition
{
	byte unknown000[0x38];
	long model_tag_index;
	byte unknown03c[0xc0 - 0x3c];
	real position_speed;
	byte unknown0c4[4];
	real power_speed;
	byte unknown0cc[0x100 - 0xcc];
	long power_off_effect_index;
	byte unknown104[4];
	long power_on_effect_index;
	real delay_time;
};

/* The motion of a scripted animation toward a target: it accelerates from its velocity, cruises, then slows
   down. The position is the part of the animation that has played, 0 to 1, and velocities are per second. The
   two distances are how far from the start the acceleration ends and the slowing down begins. */
struct s_device_motion
{
	real position;
	real velocity;
	real start;
	real target;
	real acceleration_distance;
	real deceleration_distance;
	real cruise_velocity;
	real duration;
};

/* A device (the object data). Six fields have each other's names: the ones named power belong to the position
   of the device, and position_group_index, position and position_velocity to its power. The motions and
   channels are not mixed up: position_motion with channels[0], power_motion with channels[1]. flags: 2 it
   cannot be operated, 4 it has moved, 8 and 0x10 a script plays its position and its power animation, 0x20
   and 0x40 the motion of that animation has ended, 0x80 it is updated even without a change, 0x100 its power
   lets it move. */
struct s_device
{
	long definition_index;
	byte unknown004[8];
	long next_object_index;
	long first_child_index;
	long parent_index;
	byte unknown018[0x64 - 0x18];
	point3f transform_origin;
	vector3f forward;
	vector3f up;
	byte unknown088[0xaa - 0x88];
	byte type;
	byte unknown0ab[0xc2 - 0xab];
	short team;
	long player_index;
	long owner_index;
	byte unknown0cc[0xd4 - 0xcc];
	long synchronization_index;
	byte unknown0d8[0x10e - 0xd8];
	short orientation_a_offset;
	byte unknown110[2];
	short orientation_b_offset;
	byte unknown114[0x12a - 0x114];
	short animation_state_offset;
	dword flags;
	long position_group_index;
	real position;
	real position_velocity;
	long power_group_index;
	real power;
	real power_velocity;
	short delay_ticks;
	byte unknown14a[2];
	s_device_motion position_motion;
	s_device_motion power_motion;
	c_animation_channel channels[2];
};

struct s_device_header
{
	byte unknown00[8];
	s_device *device;
};

struct s_tag_group_view
{
	dword group_tag;
};

/* an iteration over all devices */
struct s_device_iterator
{
	s_device *device;
	s_object_table_cursor iterator;
};

static inline void device_iterator_new(s_device_iterator *iterator)
{
	object_iterator_new(&iterator->iterator, DEVICE_TYPE_MASK, 0);
}

static inline bool device_iterator_next(s_device_iterator *iterator)
{
	iterator->device = (s_device *)object_advance_walk(&iterator->iterator);
	return iterator->device != NULL;
}

#define DEVICE_GET(index) (((s_device_header *)g_object_headers->data)[(index) & 0xffff].device)
#define DEVICE_GROUP_GET(index) (&((s_device_group *)g_device_groups.groups->data)[(index) & 0xffff])

void object_wake_with_parents(long object_index);
void simulation_entity_mark_changed(long index, dword mask);
long sound_play_on_node(long object_index, short value, point3f const *position, vector3f const *direction, real scale, long tag_index);
void device_groups_initialize();
void device_groups_dispose();

static inline void data_make_invalid_inlined(s_record_pool *data)
{
	data->valid = false;
}

void __stdcall device_mark_moved(long object_index);
void device_groups_create_from_scenario(void);

// Opens the table of device groups for a new map and fills it from the scenario.
// @retail 0x1064e0
void device_groups_open_for_map(void)
{
	data_make_valid_inlined(g_device_groups.groups);
	device_groups_create_from_scenario();
}

// Marks the table of device groups as unusable when a map ends.
// @retail 0x106500
void device_groups_close_with_map(void)
{
	data_make_invalid_inlined(g_device_groups.groups);
}

// Frees the groups made for this device alone, forgets both groups and stops both motions.
// @retail 0x106680
void __stdcall device_release_groups(long device_index)
{
	s_device *device = DEVICE_GET(device_index);

	if (device->position_group_index != NONE && (DEVICE_GROUP_GET(device->position_group_index)->flags & 4))
		record_pool_release(g_device_groups.groups, device->position_group_index);
	device->position_group_index = NONE;
	if (device->power_group_index != NONE && (DEVICE_GROUP_GET(device->power_group_index)->flags & 4))
		record_pool_release(g_device_groups.groups, device->power_group_index);
	device->power_group_index = NONE;
	device->position_motion.position = 0.0f;
	device->position_motion.velocity = 0.0f;
	device->position_motion.start = 0.0f;
	device->position_motion.target = 0.0f;
	device->position_motion.cruise_velocity = 0.0f;
	device->position_motion.acceleration_distance = 0.0f;
	device->position_motion.deceleration_distance = 0.0f;
	device->power_motion.position = 0.0f;
	device->power_motion.velocity = 0.0f;
	device->power_motion.start = 0.0f;
	device->power_motion.target = 0.0f;
	device->power_motion.cruise_velocity = 0.0f;
	device->power_motion.acceleration_distance = 0.0f;
	device->power_motion.deceleration_distance = 0.0f;
}

// Starts a new device with no groups, no animations and no motion; always true.
// @retail 0x106510
bool __stdcall device_reset_on_creation(long device_index, long a, long b)
{
	s_device *device = DEVICE_GET(device_index);

	device->power_group_index = NONE;
	device->position_group_index = NONE;
	device->channels[0].reset();
	device->channels[1].reset();
	device->position_motion.position = 0.0f;
	device->position_motion.velocity = 0.0f;
	device->position_motion.start = 0.0f;
	device->position_motion.target = 0.0f;
	device->position_motion.cruise_velocity = 0.0f;
	device->position_motion.acceleration_distance = 0.0f;
	device->position_motion.deceleration_distance = 0.0f;
	device->power_motion.position = 0.0f;
	device->power_motion.velocity = 0.0f;
	device->power_motion.start = 0.0f;
	device->power_motion.target = 0.0f;
	device->power_motion.cruise_velocity = 0.0f;
	device->power_motion.acceleration_distance = 0.0f;
	device->power_motion.deceleration_distance = 0.0f;
	return true;
}

// Releases the groups of a device that is being removed.
// @retail 0x106780
void __stdcall device_on_removal(long device_index)
{
	device_release_groups(device_index);
}

// Returns the group for an index in the scenario, or NONE if it is out of range or a private group.
// @retail 0x1070d0
long device_group_from_scenario_index(short group_index)
{
	long result = NONE;
	long pinned = group_index < 0 ? 0 : (group_index > ((s_scenario_device_groups_view *)g_scenario)->device_group_count - 1 ? ((s_scenario_device_groups_view *)g_scenario)->device_group_count - 1 : group_index);

	if (pinned == group_index)
	{
		result = data_datum_index(g_device_groups.groups, group_index);
		if (DEVICE_GROUP_GET(result)->flags & 4)
			result = NONE;
	}
	return result;
}

// Sets the value of a group, within 0 to 1, and puts every device in it there at once.
// @retail 0x107430
void device_group_snap_value(long group_index, real value)
{
	if (group_index != NONE)
	{
		if (0.0f > value)
			value = 0.0f;
		else if (value > 1.0f)
			value = 1.0f;
		DEVICE_GROUP_GET(group_index)->value = value;

		s_device_iterator iterator;
		device_iterator_new(&iterator);
		while (device_iterator_next(&iterator))
		{
			s_device *device = iterator.device;

			if (device->position_group_index == group_index)
			{
				device_mark_moved(iterator.iterator.object_index);
				device->position = value;
				device->position_velocity = 0.0f;
				object_wake_with_parents(iterator.iterator.object_index);
			}
			if (device->power_group_index == group_index)
			{
				device_mark_moved(iterator.iterator.object_index);
				device->power = value;
				device->power_velocity = 0.0f;
				object_wake_with_parents(iterator.iterator.object_index);
			}
		}
	}
}

// Plays an effect or a sound on a device, whichever kind the given tag is.
// @retail 0x107980
void device_play_effect(long object_index, long tag_index)
{
	if (tag_index != NONE)
	{
		s_device *device = DEVICE_GET(object_index);
		s_effect_owner owner;

		owner.object_index = device->owner_index;
		owner.player_index = device->player_index;
		owner.team = device->team;
		switch (((s_tag_group_view *)&g_tag_instances[(short)tag_index])->group_tag)
		{
		case 'effe':
			effect_start_at_object_position(object_index, &owner, device->power, tag_index, device->position, NULL, NULL);
			break;
		case 'snd!':
			sound_play_on_node(object_index, NONE, g_real_math_origin3d, g_real_math_forward3d, 1.0f, tag_index);
			break;
		}
	}
}

// Returns true if the group accepts a new target between 0 and 1. A single-change group can do so once
// per reset. Power changes play effects and position changes mark the device for synchronization.
// @retail 0x1071e0
bool __stdcall device_group_request_value(long group_index, real value)
{
	bool result = false;

	if (0.0f > value)
		value = 0.0f;
	else if (value > 1.0f)
		value = 1.0f;
	if (group_index != NONE)
	{
		s_device_group *group = DEVICE_GROUP_GET(group_index);

		if (group->value != value && (!(group->flags & 1) || !(group->flags & 2)))
		{
			group->flags |= 2;
			group->value = value;
			result = true;

			s_device_iterator iterator;
			device_iterator_new(&iterator);
			while (device_iterator_next(&iterator))
			{
				s_device *device = iterator.device;
				s_device_definition *definition = (s_device_definition *)g_tag_instances[device->definition_index & 0xffff].bytes;

				if (device->position_group_index == group_index)
				{
					device_play_effect(iterator.iterator.object_index, value > 0.0f ? definition->power_on_effect_index : definition->power_off_effect_index);
					object_wake_with_parents(iterator.iterator.object_index);
				}
				if (device->power_group_index == group_index)
				{
					s_device *object = DEVICE_GET(iterator.iterator.object_index);
					if (object->synchronization_index != NONE)
						simulation_entity_mark_changed(object->synchronization_index, 0x800);
					object_wake_with_parents(iterator.iterator.object_index);
				}
			}
		}
	}
	return result;
}

// Asks the group of the device's position (the fields named power) for a value; true if it changed.
// @retail 0x107140
bool device_request_position(long device_index, real value)
{
	bool result = false;

	if (device_index != NONE)
	{
		s_device *device = DEVICE_GET(device_index);
		if (device->power_group_index != NONE)
			result = device_group_request_value(device->power_group_index, value);
		object_wake_with_parents(device_index);
	}
	return result;
}

// Sets a device's power (the fields named position) at once and asks its power group for the same.
// @retail 0x107190
void device_switch_power(long device_index, real value)
{
	if (device_index != NONE)
	{
		s_device *device = DEVICE_GET(device_index);
		device_mark_moved(device_index);
		device->position = value;
		object_wake_with_parents(device_index);
		device_group_request_value(device->position_group_index, value);
	}
}

// Puts every group and its devices back to the starting value and lets the group change again.
// @retail 0x1073c0
void device_groups_reset(void)
{
	s_record_pool_iterator iterator;
	s_device_group *group;

	iterator.data = g_device_groups.groups;
	iterator.index = NONE;
	while ((group = (s_device_group *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		device_group_snap_value(iterator.datum_index, group->desired_value);
		group->flags &= ~2;
	}
}

// Marks a device and the devices attached to it as moved and wakes them.
// @retail 0x107520
void __stdcall device_mark_moved(long object_index)
{
	s_device *device = DEVICE_GET(object_index);

	if ((1 << device->type) & DEVICE_TYPE_MASK)
	{
		device->flags |= 4;
		object_wake_with_parents(object_index);
	}
	for (long child_index = device->first_child_index; child_index != NONE; child_index = DEVICE_GET(child_index)->next_object_index)
		device_mark_moved(child_index);
}

// Sets whether a group may change only once, forgets earlier changes and wakes its devices.
// @retail 0x107630
void device_group_set_single_change(long group_index, bool flag)
{
	if (group_index != NONE)
	{
		s_device_group *group = DEVICE_GROUP_GET(group_index);

		if (flag)
			group->flags |= 1;
		else
			group->flags &= ~1;
		group->flags &= ~2;

		s_device_iterator iterator;
		device_iterator_new(&iterator);
		while (device_iterator_next(&iterator))
		{
			s_device *device = iterator.device;

			if (device->position_group_index == group_index)
				object_wake_with_parents(iterator.iterator.object_index);
			if (device->power_group_index == group_index)
				object_wake_with_parents(iterator.iterator.object_index);
		}
	}
}

// Operation requires a power group target of 1, even if the device is still powering up. Device flag 2,
// a missing position group or a position group that has used its one change prevents operation.
// @retail 0x107870
bool device_can_be_operated(long device_index)
{
	s_device *device = DEVICE_GET(device_index);
	bool result = false;

	if (device->power_group_index != NONE)
	{
		s_device_group *power_group = DEVICE_GROUP_GET(device->power_group_index);
		s_device_group *position_group = DEVICE_GROUP_GET(device->position_group_index);
		bool active = true;

		if ((power_group->flags & 1) && (power_group->flags & 2))
			active = false;
		if (device->flags & 2)
			active = false;
		result = position_group->value != 1.0f ? false : active;
	}
	return result;
}

// Makes a group for each one of the scenario, with its starting value and its change once flag.
// @retail 0x107a30
void device_groups_create_from_scenario(void)
{
	s_scenario_device_groups_view *scenario = (s_scenario_device_groups_view *)g_scenario;

	for (long i = 0; i < scenario->device_group_count; i++)
	{
		s_scenario_device_group *scenario_group = &scenario->device_groups[i];
		word flags = 0;
		real value;

		if (scenario_group->flags & 1)
			flags = 1;
		value = scenario_group->initial_value;

		long group_index = record_pool_allocate(g_device_groups.groups);
		if (group_index != NONE)
		{
			s_device_group *group = DEVICE_GROUP_GET(group_index);
			group->value = value;
			group->desired_value = value;
			group->flags = flags;
		}
	}
}

/* a control (object type 8); flag 1: it can be used from both sides */
struct s_control
{
	byte unknown000[0x1cc];
	byte control_flags;
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

// Tells whether a control can be used by someone looking that way; some work from one side only.
// @retail 0x1078f0
bool control_is_usable_from_direction(long control_index, vector3f const *direction)
{
	s_control *control = (s_control *)object_try_get(control_index, 0x100);
	s_object_marker marker;
	bool result = true;

	if (control && !(control->control_flags & 1))
	{
		if (object_find_markers(control_index, 0x500008f, &marker, 1, false) == 1 &&
			dot3f(direction, &marker.matrix.forward) > 0.0f)
		{
			result = false;
		}
	}
	return result;
}

/* a model definition: its render model */
struct s_device_model_definition
{
	byte unknown00[4];
	long render_model_tag_index;
};

PRIVATE inline bool device_channel_valid(c_animation_channel const *channel)
{
	return channel->graph_tag_index != NONE && channel->animation_id.index != NONE;
}

/* the length of one game tick in seconds */
PRIVATE inline real device_tick_length()
{
	return g_game_time_globals->rate;
}

/* samples a device's two channels */
PRIVATE __forceinline void device_channels_sample(long device_index, s_device *device, void const *render_model,
	dword const *node_mask, long node_count, real_quaternion_transform *transforms)
{
	if (device->animation_state_offset != NONE)
	{
		if (device_channel_valid(&device->channels[0]))
			device->channels[0].sample(render_model, 1.0f, node_mask, node_count, transforms, 0, device_index);
		if (device_channel_valid(&device->channels[1]))
			device->channels[1].sample(render_model, 1.0f, node_mask, node_count, transforms, 0, device_index);
	}
}

// Samples the device's two animation channels into its node orientations.
// @retail 0x107000
void __stdcall device_adjust_node_orientations(long device_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	s_device *device = DEVICE_GET(device_index);
	s_device_definition *definition = (s_device_definition *)g_tag_instances[device->definition_index & 0xffff].bytes;

	if (definition->model_tag_index != NONE)
	{
		s_device_model_definition *model = (s_device_model_definition *)g_tag_instances[definition->model_tag_index & 0xffff].bytes;

		if (model->render_model_tag_index != NONE)
		{
			void const *render_model = g_tag_instances[model->render_model_tag_index & 0xffff].bytes;
			device_channels_sample(device_index, device, render_model, node_mask, node_count, transforms);
		}
	}
}

/* The group indices have each other's names, as in s_device. For private groups, flag 1 starts the
   device open, 2 starts it without power and 4 allows one position change. Flag 8 sets device flag 1
   and 0x10 prevents operation regardless of group ownership. */
struct s_device_placement
{
	byte unknown00[0x34];
	short position_group_index;
	short power_group_index;
	dword flags;
};

bool device_play_position_animation(long name, long device_index);
bool device_play_power_animation(long name, long device_index);

// Gives a placed device its groups, shared or its own, and its starting values, flags and animations.
// @retail 0x1076e0
void __stdcall device_apply_scenario_placement(long device_index, s_device_placement const *placement)
{
	s_device *device = DEVICE_GET(device_index);

	if (placement->position_group_index == NONE)
	{
		real value = (placement->flags & 2) ? 0.0f : 1.0f;
		long group_index = record_pool_allocate(g_device_groups.groups);

		if (group_index != NONE)
		{
			s_device_group *group = DEVICE_GROUP_GET(group_index);

			group->value = value;
			group->desired_value = value;
			group->flags = 4;
		}
		device->position_group_index = group_index;
	}
	else
	{
		device->position_group_index = device_group_from_scenario_index(placement->position_group_index);
	}
	if (placement->power_group_index == NONE)
	{
		real value = (placement->flags & 1) ? 1.0f : 0.0f;
		dword flags = ((placement->flags & 4) | 0x10) >> 2;
		long group_index = record_pool_allocate(g_device_groups.groups);

		if (group_index != NONE)
		{
			s_device_group *group = DEVICE_GROUP_GET(group_index);

			group->value = value;
			group->desired_value = value;
			group->flags = flags;
		}
		device->power_group_index = group_index;
	}
	else
	{
		device->power_group_index = device_group_from_scenario_index(placement->power_group_index);
	}
	device->position = DEVICE_GROUP_GET(device->position_group_index)->value;
	device->power = DEVICE_GROUP_GET(device->power_group_index)->value;
	if (placement->flags & 8)
		device->flags |= 1;
	if (placement->flags & 0x10)
		device->flags |= 2;
	device_play_position_animation(0x8000080, device_index);
	device_play_power_animation(0x5000081, device_index);
	device->flags |= 0x80;
}

/* a machine's own flags, after the device data */
struct s_device_machine_view
{
	byte unknown000[0x1cc];
	dword flags;
};

#define DEVICE_PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Supplies effects and sounds with a value clamped to 0 through 1. A positive value sets active.
// Unknown names return false and leave both outputs alone.
// @retail 0x106d70
bool __stdcall device_export_function(long device_index, long name, real *value, bool *active)
{
	s_device *device = DEVICE_GET(device_index);
	s_device_definition *definition = (s_device_definition *)g_tag_instances[device->definition_index & 0xffff].bytes;
	bool result = true;
	real function_value = 0.0f;

	switch (name)
	{
	// This is the fraction of the opening delay that has elapsed.
	case 0x5000561:
		if (definition->delay_time > 0.0f)
			function_value = device_tick_length() / definition->delay_time * (real)device->delay_ticks;
		break;
	// This is the current power level.
	case 0x5000081:
		function_value = device->position;
		break;
	// This stays on through position 0.9.
	case 0x40005ab:
		function_value = (real)(device->power <= 0.9f);
		break;
	// Zero power sets this signal. For machines with a position group, any flag in 0xd or a spent
	// single change also sets it. Full opening or machine flag 0x10 overrides all of these and clears it.
	case 0x6000560:
		if (device->position == 0.0f)
			function_value = 1.0f;
		if (device->type == 7 && device->power_group_index != NONE)
		{
			s_device_group *group = DEVICE_GROUP_GET(device->power_group_index);
			dword machine_flags = ((s_device_machine_view *)device)->flags;

			if (machine_flags & 0xd)
				function_value = 1.0f;
			if (group->flags & 1)
			{
				// Written this way to match the original's code.
				word flags = group->flags;
				word const &kept = flags;

				if ((kept & 2) && (group->flags & 2))
					function_value = 1.0f;
			}
			if (device->power == 1.0f || (machine_flags & 0x10))
			{
				function_value = 0.0f;
				break;
			}
		}
		break;
	// This is the current position.
	case 0x8000080:
		function_value = device->power;
		break;
	// This measures the rate of power change relative to the speed in the tag.
	case 0xf00055e:
		if (device->position_velocity != 0.0f)
		{
			function_value = 0.0f;
			if (definition->position_speed != 0.0f)
				function_value = (real)fabs(device->position_velocity) / definition->position_speed;
		}
		break;
	// Position speed is relative to the scripted cruise speed during a script or the tag speed otherwise.
	case 0x1200055f:
		if (device->power_velocity != 0.0f)
		{
			function_value = 0.0f;
			if (device->flags & 8)
			{
				if (!(device->flags & 0x20) && !(0.0001f > fabs(device->position_motion.cruise_velocity)))
					function_value = (real)fabs(device->power_velocity) / (real)fabs(device->position_motion.cruise_velocity);
			}
			else if (!(0.0001f > fabs(definition->power_speed)))
			{
				function_value = (real)fabs(device->power_velocity) / definition->power_speed;
			}
		}
		break;
	default:
		result = false;
		break;
	}
	if (result)
	{
		function_value = DEVICE_PIN(function_value, 0.0f, 1.0f);
		*value = function_value;
		*active = function_value > 0.0f;
	}
	return result;
}

bool __stdcall device_advance_tick(long device_index);

/* the object type of the devices: its callbacks, and in types what a device is built on (object, device) */
struct s_device_type_definition
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	long unknown0c;
	void (*initialize)(void);
	void (*dispose)(void);
	void (*field_c_5)(void);
	void (*field_10_2)(void);
	void *unknown20[3];
	bool (__stdcall *handler2c)(long, long, long);
	void (__stdcall *handler30)(long, s_device_placement const *);
	void (__stdcall *handler34)(long);
	void *handler38;
	void (__stdcall *handler3c)(long);
	bool (__stdcall *handler40)(long);
	void *unknown44[2];
	bool (__stdcall *handler4c)(long, long, real *, bool *);
	void *unknown50[7];
	void (__stdcall *handler6c)(long, dword const *, long, real_quaternion_transform *);
	void *unknown70[4];
	void (__stdcall *handler80)(dword);
	void *types[2];
	byte unknown8c[0xc8 - 0x8c];
};

void __stdcall callback_ignore_argument(dword value);
struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
extern s_device_type_definition g_object_type_device;

s_device_type_definition g_object_type_device =
{
	"device",
	'devi',
	0x1cc,
	NONE,
	NONE,
	device_groups_initialize,
	device_groups_dispose,
	device_groups_open_for_map,
	device_groups_close_with_map,
	{ 0, 0, 0 },
	device_reset_on_creation,
	device_apply_scenario_placement,
	device_release_groups,
	0,
	device_on_removal,
	device_advance_tick,
	{ 0, 0 },
	device_export_function,
	{ 0, 0, 0, 0, 0, 0, 0 },
	device_adjust_node_orientations,
	{ 0, 0, 0, 0 },
	callback_ignore_argument,
	{ &g_object_type_base, &g_object_type_device }
};

void control_touched_by_unit(long control_index, long unit_index);

// Passes a unit's touch on to the device when it is a control.
// @retail 0x107840
void device_touched_by_unit(long device_index, long unit_index)
{
	if (DEVICE_GET(device_index)->type == 8)
		control_touched_by_unit(device_index, unit_index);
}

/* whether a device has an animation state, and the state */
PRIVATE inline bool device_has_animation_state(long device_index)
{
	return DEVICE_GET(device_index)->animation_state_offset != NONE;
}

PRIVATE inline s_animation_state *device_get_animation_state(s_device *device)
{
	return (s_animation_state *)((byte *)device + device->animation_state_offset);
}

/* plays the named animation on one of a device's two channels, or else the overlay of that name */
PRIVATE __forceinline bool device_channel_play(long name, long device_index, short channel_index)
{
	bool result = false;

	if (device_index != NONE && device_has_animation_state(device_index))
	{
		s_device *device = DEVICE_GET(device_index);
		s_animation_state *state = device_get_animation_state(device);
		c_animation_channel *channel = &device->channels[channel_index];

		result = state->channel_play_named(channel, name, 0x40);
		if (!result)
			result = state->overlay_play_for_class(channel, 0x40, 0x7000101, 0x7000101, name);
		object_wake_with_parents(device_index);
	}
	return result;
}

// Plays the named animation, or the overlay of that name, on the channel that follows the position.
// @retail 0x1086e0
bool device_play_position_animation(long name, long device_index)
{
	return device_channel_play(name, device_index, 0);
}

// Plays the named animation, or the overlay of that name, on the channel that follows the power.
// @retail 0x1087c0
bool device_play_power_animation(long name, long device_index)
{
	return device_channel_play(name, device_index, 1);
}

// Puts a named animation on the power channel for a script to run, or goes back to the default one.
// @retail 0x108530
bool device_change_power_animation(long device_index, long name)
{
	bool result = false;

	if (device_index != NONE && object_try_get(device_index, DEVICE_TYPE_MASK))
	{
		s_device *device = DEVICE_GET(device_index);

		if (device->animation_state_offset != NONE)
		{
			device->power_motion.position = 0.0f;
			device->power_motion.velocity = 0.0f;
			device->power_motion.start = 0.0f;
			device->power_motion.target = 0.0f;
			device->power_motion.cruise_velocity = 0.0f;
			device->power_motion.acceleration_distance = 0.0f;
			device->power_motion.deceleration_distance = 0.0f;
			result = device_play_power_animation(name, device_index);
			if (!result)
				device_play_power_animation(0x5000081, device_index);
			object_wake_with_parents(device_index);
			if (result)
				device->flags |= 0x10;
			else
				device->flags &= ~0x10;
		}
	}
	return result;
}

#define PIN(x, low, high) ((x) < (low) ? (low) : ((x) > (high) ? (high) : (x)))

/* Starts a motion from the current position toward a target, both within 0 to 1. The times are in seconds:
   duration in all, of which ramp_up_time is for getting from the first velocity to the cruising one and
   ramp_down_time for getting to the last one. With no duration the motion is at its target at once. */
// @retail 0x107ab0
void device_motion_start(s_device_motion *motion, real target, real duration, real ramp_up_time,
	real ramp_down_time, real final_velocity, real initial_velocity)
{
	duration = duration > 0.0f ? duration : 0.0f;
	ramp_up_time = ramp_up_time > 0.0f ? ramp_up_time : 0.0f;
	ramp_down_time = ramp_down_time > 0.0f ? ramp_down_time : 0.0f;
	ramp_up_time = ramp_up_time > duration ? duration : ramp_up_time;

	real remaining = duration - ramp_up_time;
	ramp_down_time = remaining > ramp_down_time ? ramp_down_time : remaining;

	real position = PIN(motion->position, 0.0f, 1.0f);
	target = PIN(target, 0.0f, 1.0f);

	real delta = target - position;

	motion->position = target;
	motion->start = target;
	motion->target = target;
	motion->acceleration_distance = 0.0f;
	motion->deceleration_distance = 0.0f;
	motion->velocity = 0.0f;
	motion->cruise_velocity = 0.0f;
	motion->duration = duration;
	if (!(0.0001f > (real)fabs(duration)))
	{
		if (!(0.000001f > (real)fabs(delta)))
		{
			real distance = (real)fabs(delta);
			motion->position = position;
			motion->start = position;
			motion->target = target;
			motion->acceleration_distance = 0.0f;
			motion->deceleration_distance = distance;
			motion->velocity = initial_velocity;
			motion->cruise_velocity = 0.0f;
			real half_ramp_up_time = ramp_up_time * 0.5f;
			real half_ramp_down_time = ramp_down_time * 0.5f;
			real denominator = duration - ramp_up_time - ramp_down_time + half_ramp_up_time + half_ramp_down_time;
			if (denominator != 0.0f)
			{
				motion->cruise_velocity = (delta - half_ramp_up_time * initial_velocity - half_ramp_down_time * final_velocity) / denominator;
			}
			else
			{
				motion->cruise_velocity = delta / duration;
			}
			if (ramp_up_time > 0.0f)
			{
				real acceleration = (motion->cruise_velocity - initial_velocity) / ramp_up_time;

				if (acceleration != 0.0f)
				{
					motion->acceleration_distance = (motion->cruise_velocity * motion->cruise_velocity - initial_velocity * initial_velocity) /
						(acceleration * 2.0f);
				}
			}
			if (ramp_down_time > 0.0f)
			{
				real deceleration = (final_velocity - motion->cruise_velocity) / ramp_down_time;

				if (deceleration != 0.0f)
				{
					motion->deceleration_distance = distance - (final_velocity * final_velocity -
						motion->cruise_velocity * motion->cruise_velocity) / (deceleration * 2.0f);
				}
			}
		}
	}
}

/* starts the position motion of a device, if a script has put an animation on its position channel */
// @retail 0x108600
void device_position_motion_start(long device_index, real target, real duration, real ramp_up_time, real ramp_down_time,
	bool keep_velocity)
{
	if (device_index != NONE)
	{
		s_device *device = (s_device *)object_try_get(device_index, DEVICE_TYPE_MASK);

		if (device && (device->flags & 8))
		{
			device->flags &= ~0x20;
			device_motion_start(&device->position_motion, target, duration, ramp_up_time, ramp_down_time, 0.0f,
				keep_velocity ? device->position_motion.velocity : 0.0f);
			object_wake_with_parents(device_index);
		}
	}
}

/* starts the power motion of a device, if a script has put an animation on its power channel */
// @retail 0x108670
void device_power_motion_start(long device_index, real target, real duration, real ramp_up_time, real ramp_down_time)
{
	if (device_index != NONE)
	{
		s_device *device = (s_device *)object_try_get(device_index, DEVICE_TYPE_MASK);

		if (device && (device->flags & 0x10))
		{
			device->flags &= ~0x40;
			device_motion_start(&DEVICE_GET(device_index)->power_motion, target, duration, ramp_up_time,
				ramp_down_time, 0.0f, 0.0f);
			object_wake_with_parents(device_index);
		}
	}
}

#include "quaternion_and_segment_math.h"

bool object_has_animation_state(long object_index);
bool object_stores_pose(long object_index);
void object_blend_node_orientations(long object_index, real seconds);
transform4x3f *object_node_transform(long object_index, short node_index);
void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
void orientation_from_matrix4x3(transform4x3f const *matrix, rigid_transform_scaled *out);
void quaternion_transform_multiply(real_quaternion_transform const *a, real_quaternion_transform *out,
	real_quaternion_transform const *b);
real vector3f_normalize_get_length(vector3f *vector);
struct s_location;
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward,
	vector3f const *up, s_location const *location, bool unknown);
void __stdcall object_refresh_nodes_and_bounds(long object_index);

struct s_device_model
{
	byte unknown00[4];
	long render_model_index;
};

PRIVATE inline real device_translation_distance_squared(point3f const *a, point3f const *b)
{
	vector3f difference;
	difference.i = a->x - b->x;
	difference.j = a->y - b->y;
	difference.k = a->z - b->z;
	return difference.k * difference.k + difference.j * difference.j + difference.i * difference.i;
}

// Returns true if the named position animation starts, falling back to the default on failure.
// The seconds parameter sets the pose blend time. An unattached device moves to the old scripted pose
// before switching animations. Even attached devices can carry speed over to the new animation.
// @retail 0x107ed0
bool __stdcall device_change_position_animation(long device_index, long name, real seconds)
{
	bool result = false;
	if (device_index != NONE)
	{
		s_device *device = (s_device *)object_try_get(device_index, DEVICE_TYPE_MASK);
		if (device)
		{
			s_device_definition *definition = (s_device_definition *)g_tag_instances[device->definition_index & 0xffff].bytes;
			if (definition->model_tag_index != NONE)
			{
				s_device_model *model = (s_device_model *)g_tag_instances[definition->model_tag_index & 0xffff].bytes;
				if (model->render_model_index != NONE)
				{
					long render_model = (long)g_tag_instances[model->render_model_index & 0xffff].bytes;
					if (object_has_animation_state(device_index))
					{
						s_animation_state *state = device_get_animation_state(device);
						bool had_animation = false;
						real speed = 0.0f;
						transform4x3f original;
						transform4x3f adjusted;
						transform4x3f start;
						matrix4x3_from_position_and_axes(&original, &device->transform_origin, &device->forward, &device->up);
						adjusted = original;
						if (device->flags & 8)
						{
							transform4x3f sampled;
							c_animation_in_graph animation = device->channels[0].animation_id;
							// Written this way to match the original's code.
							real time = (real)(device->channels[0].frame_position * (1.0f / 30.0f));
							state->animation_matrix_get(animation, 0.0f, render_model, &start);
							state->animation_matrix_get(animation, time, render_model, &sampled);
							long node = state->node_find(0xd000533);
							if (node != NONE)
							{
								adjusted = *object_node_transform(device_index, (short)node);
							}
							else
							{
								transform4x3f inverse;
								transform4x3f relative;
								matrix4x3_invert(&start, &inverse);
								matrix4x3_concatenate(&sampled, &inverse, &relative);
								matrix4x3_concatenate(&adjusted, &relative, &adjusted);
							}
							had_animation = true;
							real step = device_tick_length();
							if (step > 0.0f && time - step > 0.0f)
							{
								state->animation_matrix_get(animation, time - step, render_model, &start);
								real distance_squared = device_translation_distance_squared(&sampled.position, &start.position);
								if (distance_squared > 0.0f)
									speed = (real)sqrt(distance_squared) / step;
							}
						}
						device->position_motion.position = 0.0f;
						device->position_motion.velocity = 0.0f;
						device->position_motion.start = 0.0f;
						device->position_motion.target = 0.0f;
						device->position_motion.cruise_velocity = 0.0f;
						device->position_motion.acceleration_distance = 0.0f;
						device->position_motion.deceleration_distance = 0.0f;
						device->power = 0.0f;
						device->power_velocity = 0.0f;
						if (had_animation && device->parent_index == NONE)
						{
							vector3f forward = adjusted.forward;
							vector3f up = adjusted.up;
							vector3f_normalize_get_length(&forward);
							vector3f_normalize_get_length(&up);
							if (!(fabs(original.position.x - adjusted.position.x) < 0.0001f &&
								fabs(original.position.y - adjusted.position.y) < 0.0001f &&
								fabs(original.position.z - adjusted.position.z) < 0.0001f &&
								fabs(original.forward.i - forward.i) < 0.0001f &&
								fabs(original.forward.j - forward.j) < 0.0001f &&
								fabs(original.forward.k - forward.k) < 0.0001f &&
								fabs(original.up.i - up.i) < 0.0001f &&
								fabs(original.up.j - up.j) < 0.0001f &&
								fabs(original.up.k - up.k) < 0.0001f))
							{
								object_set_position_and_axes(device_index, &adjusted.position, &forward, &up, NULL, false);
								if (object_stores_pose(device_index))
								{
									s_device *object = DEVICE_GET(device_index);
									real_quaternion_transform *b = (real_quaternion_transform *)((byte *)object + object->orientation_b_offset);
									real_quaternion_transform *a = (real_quaternion_transform *)((byte *)object + object->orientation_a_offset);
									real_quaternion_transform orientation;
									orientation_from_matrix4x3(&original, (rigid_transform_scaled *)&orientation);
									quaternion_transform_multiply(&orientation, b, b);
									quaternion_transform_multiply(&orientation, a, a);
									transform4x3f current;
									transform4x3f current_inverse;
									matrix4x3_from_position_and_axes(&current, &device->transform_origin, &device->forward, &device->up);
									matrix4x3_invert(&current, &current_inverse);
									orientation_from_matrix4x3(&current_inverse, (rigid_transform_scaled *)&orientation);
									quaternion_transform_multiply(&orientation, b, b);
									quaternion_transform_multiply(&orientation, a, a);
								}
							}
						}
						if (seconds > 0.0f && object_stores_pose(device_index))
							object_blend_node_orientations(device_index, seconds);
						result = device_play_position_animation(name, device_index);
						if (!result)
						{
							device_play_position_animation(0x8000080, device_index);
						}
						else if (speed > 0.0f)
						{
							c_animation_in_graph animation = device->channels[0].animation_id;
							real duration = device->channels[0].get_duration();
							if (duration > 0.0f)
							{
								state->animation_matrix_get(animation, 0.0f, render_model, &original);
								state->animation_matrix_get(animation, duration, render_model, &start);
								real distance_squared = device_translation_distance_squared(&start.position, &original.position);
								if (distance_squared > 0.0f)
									// Scale the old speed by the distance between the new endpoints.
									device->position_motion.velocity = (real)sqrt(distance_squared) * speed;
							}
						}
						object_wake_with_parents(device_index);
						object_refresh_nodes_and_bounds(device_index);
						device->flags |= 4;
						if (result)
							device->flags |= 8;
						else
							device->flags &= ~8;
					}
				}
			}
		}
	}
	return result;
}

void __stdcall object_play_animation_event(long user, real frame, s_animation_frame_event const *event);

PRIVATE inline long device_motion_sign(real value)
{
	return value != 0.0f ? (value < 0.0f ? -1 : 1) : 0;
}

// Advances a motion by one tick and sets its channel to the new point; true when it has arrived.
// @retail 0x107cc0
bool device_motion_update(long device_index, s_device_motion *motion, s_animation_state *state,
	c_animation_channel *channel, real position, real *out_position)
{
	s_device *device = DEVICE_GET(device_index);
	bool result = false;
	real current = position;
	if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
	{
		real remaining = motion->target - motion->position;
		real distance = (real)fabs(motion->position - motion->start);
		real absolute_remaining = (real)fabs(remaining);
		if (!(absolute_remaining < 0.000001f))
		{
			real step = device_tick_length();
			if (distance < motion->acceleration_distance)
			{
				distance = motion->acceleration_distance - distance;
				if (!(fabs(distance) < 0.000001f))
					motion->velocity += (motion->cruise_velocity * motion->cruise_velocity - motion->velocity * motion->velocity) / (2.0f * distance) * step;
			}
			else if (distance > motion->deceleration_distance)
			{
				// Written this way to match the original's code.
				*(volatile dword *)&distance = *(dword *)&absolute_remaining;
				if (!(fabs(distance) < 0.000001f))
					motion->velocity += (0.0f - motion->velocity * motion->velocity / (2.0f * distance)) * step;
			}
			else
				motion->velocity = motion->cruise_velocity;
			motion->position += motion->velocity * step;
			if (device_motion_sign(motion->target - motion->position) != device_motion_sign(remaining))
			{
				motion->position = motion->target;
				result = true;
			}
		}
		else
		{
			motion->position = motion->target;
			result = true;
		}
		motion->position = DEVICE_PIN(motion->position, 0.0f, 1.0f);
		current = motion->position;
		channel->set_frame_ratio_and_advance(current, state, object_play_animation_event, device_index);
		device->flags |= 4;
	}
	if (out_position)
		*out_position = current;
	return result;
}

bool device_motion_update(long device_index, s_device_motion *motion, s_animation_state *state,
	c_animation_channel *channel, real position, real *out_position);
bool real_approach_with_acceleration(real *position, real *velocity, real target, real time_step, real speed,
	real acceleration, bool wrap, real lower, real upper);
void __stdcall object_refresh_nodes_and_bounds(long object_index);
void machine_keyframe_rigid_bodies(long object_index, bool value);
struct s_index_pair
{
	long index;
	byte field_4[2];
	short index2;
};
bool animation_channel_has_animation(s_index_pair const *pair);

// Returns true while the device needs updates. Group motion uses power to set position speed and
// acceleration and waits out the opening delay at position zero. A position script suspends both group
// updates. A power script advances its animation without changing the device's power level.
// @retail 0x106790
bool __stdcall device_advance_tick(long device_index)
{
	s_device *device = DEVICE_GET(device_index);
	byte const *saved_definition = g_tag_instances[device->definition_index & 0xffff].bytes;
	bool result = false;
	s_animation_state *state = NULL;
	if (device_has_animation_state(device_index))
		state = device_get_animation_state(device);
	device->flags &= ~0x100;
	if (device->flags & 8)
	{
		if (!(device->flags & 0x20))
		{
			real previous = device->power;
			real position;
			bool finished = device_motion_update(device_index, &device->position_motion,
				state, &device->channels[0], previous, &position);
			device->power = position;
			device->power_velocity = (position - previous) / device_tick_length();
			if (finished)
				device->flags |= 0x20;
			else
				device->flags &= ~0x20;
			device_mark_moved(device_index);
			result = true;
		}
	}
	else if (device->power_group_index != NONE)
	{
		s_device_group *group = DEVICE_GROUP_GET(device->power_group_index);
		if (group->value == device->power && device->power_velocity == 0.0f && !(device->flags & 0x80))
		{
			device->delay_ticks = 0;
		}
		else
		{
			if (state && device_channel_valid(&device->channels[0]))
				device->channels[0].set_frame_ratio(device->power);
			real acceleration = *(real const *)(saved_definition + 0xcc) * device->position;
			acceleration += *(real const *)(saved_definition + 0xd4) * (1.0f - device->position);
			real speed = *(real const *)(saved_definition + 0xc8) * device->position;
			speed += *(real const *)(saved_definition + 0xd0) * (1.0f - device->position);
			bool increasing = device->power_velocity > 0.0f;
			device->flags = acceleration > 0.0f && speed > 0.0f ?
				device->flags | 0x100 : device->flags & ~0x100;
			if (!((real)device->delay_ticks * device_tick_length() >= *(real const *)(saved_definition + 0x10c)) &&
				device->power == 0.0f && !(device->power > group->value))
			{
				++device->delay_ticks;
				if (device->delay_ticks == 1)
					device_play_effect(device_index, *(long const *)(saved_definition + 0x114));
			}
			else
			{
				// Compare velocities before and after the step to detect starts and reversals.
				real local_c01284_2 = device->power_velocity;
				real previous = device->power;
				if (fabs(local_c01284_2) > speed)
					device->power_velocity = increasing ? speed : 0.0f - speed;
				bool reached = real_approach_with_acceleration(&device->power, &device->power_velocity,
					group->value, device_tick_length(), speed, acceleration,
					(*(byte const *)(saved_definition + 0xbc) & 1) != 0, 0.0f, 1.0f);
				if (reached)
					device_play_effect(device_index, increasing ? *(long const *)(saved_definition + 0xf0) : *(long const *)(saved_definition + 0xf8));
				else if (device->power_velocity != 0.0f && device->power_velocity * local_c01284_2 <= 0.0f)
					device_play_effect(device_index, device->power_velocity > local_c01284_2 ? *(long const *)(saved_definition + 0xe0) :
						*(long const *)(saved_definition + 0xe8));
				if (previous != device->power || (device->flags & 0x80))
				{
					device_mark_moved(device_index);
					if (state && device_channel_valid(&device->channels[0]))
						device->channels[0].set_frame_ratio_and_advance(device->power, state,
							(animation_event_callback)object_play_animation_event, device_index);
				}
			}
			result = true;
		}
	}
	if (device->flags & 0x10)
	{
		if (!(device->flags & 0x40))
		{
			bool finished = device_motion_update(device_index, &device->power_motion,
				state, &device->channels[1], 0.0f, NULL);
			if (finished)
				device->flags |= 0x40;
			else
				device->flags &= ~0x40;
			device_mark_moved(device_index);
			result = true;
		}
	}
	else if (!(device->flags & 8) && device->position_group_index != NONE)
	{
		s_device_group *group = DEVICE_GROUP_GET(device->position_group_index);
		bool moving = group->value != device->position || device->position_velocity != 0.0f;
		if (moving)
		{
			if (state && animation_channel_has_animation((s_index_pair const *)&device->channels[1]))
				device->channels[1].set_frame_ratio(device->position);
			real previous = device->position;
			real_approach_with_acceleration(&device->position, &device->position_velocity, group->value, device_tick_length(),
				*(real const *)(saved_definition + 0xc0), *(real const *)(saved_definition + 0xc4), false, 0.0f, 1.0f);
			if (previous != device->position)
			{
				device_mark_moved(device_index);
				if (state && animation_channel_has_animation((s_index_pair const *)&device->channels[1]))
					device->channels[1].set_frame_ratio_and_advance(device->position, state,
						(animation_event_callback)object_play_animation_event, device_index);
			}
			result = true;
		}
	}
	if (((device->flags & 8) || device->power_group_index != NONE) && (device->flags & 0x80))
	{
		if ((1 << ((byte *)g_object_headers->data)[(device_index & 0xffff) * 12 + 3]) & 0x80)
		{
			object_refresh_nodes_and_bounds(device_index);
			machine_keyframe_rigid_bodies(device_index, true);
		}
		if (device_index == NONE || *((byte *)DEVICE_GET(device_index) + 0xb3) <= 0)
			device->flags &= ~0x80;
		return true;
	}
	return result;
}
