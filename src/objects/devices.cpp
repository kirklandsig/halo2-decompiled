// @flags /O2 /arch:SSE /Gr
// Machines, controls and light fixtures follow power and position targets in shared or private groups.
// Both values normally run from 0 to 1. Position is the place in the device's position animation,
// not a point in the world. For a door, 0 is closed and 1 is open.
// For each target, device_apply_scenario_placement uses a group from the map or creates one for this device.
// device_groups_create_from_scenario copies starting values unchecked from the scenario (the map's
// placement data). Requests and snaps (immediate changes) clamp targets to [0, 1].
//
// device_advance_tick moves each device toward its targets.
//
// The second subject is scripted motion. A level script can take a channel away from its group.
// device_change_position_animation and device_change_power_animation select an animation and give the
// script control. device_position_motion_start and device_power_motion_start then set a target and a
// duration. device_motion_update advances the motion each tick.
// A position script suspends both group updates.
// A power script drives only the power animation and leaves the power level alone.
// Finishing a motion leaves the script in control of its channel.
// device_can_be_operated checks the device's state.
// control_is_usable_from_direction checks which side allows use.
// device_export_function supplies values to effects and sounds.

#include "tag_groups.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "scratch_pose.h"
#include "animation_channel_state.h"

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

#include "devices.h"
#include "record_pool.h"
#include "simulation_entity_create.h"
#include "sound_play_requests.h"
#include "sound_playback.h"
#include "sound_sources.h"
#include "object_queries.h"
#include "game_engine_defaults.h"
#include "object_base_type.h"
#include "device_control.h"
#include "object_memory_and_update.h"
#include "object_attachment.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "vector_magnitudes.h"
#include "object_transforms.h"
#include "machine_object_type.h"
#include "motion_smoothing.h"
#include "quaternion_and_segment_math.h"
#include "model_tag.h"
#include "tag_links.h"
#include "layout_checks.h"
#include "object_datum.h"
#include "object_dispatch.h"
#include "simulation_object_state.h"

enum { _tag_code_device = 'devi' };

// Each channel tracks one animation and its current frame.
enum e_device_channel
{
	_device_channel_position = 0,
	_device_channel_power,
	k_device_channel_count
};

// These string IDs name a facing marker (a place and direction on the model), an animated part
// of the model (a node), two animations and the values sent to effects and sounds.
enum
{
	_marker_control_facing = 0x500008f,
	_device_position_node = 0xd000533,
	_device_function_locked = 0x6000560,
	_device_string_position = 0x8000080,
	_device_string_power = 0x5000081,
	_device_function_delay_fraction = 0x5000561,
	_device_function_at_or_below_open_threshold = 0x40005ab,
	_device_function_power_speed_ratio = 0xf00055e,
	_device_function_position_speed_ratio = 0x1200055f
};

#define k_device_group_single_change_flag 1
#define k_device_group_changed_flag 2
#define k_device_group_private_flag 4

#define k_scenario_device_group_single_change_flag 1
#define k_device_placement_initially_open_flag 1
#define k_device_placement_initially_unpowered_flag 2
#define k_device_placement_single_change_flag 4
// Placement bit 3 becomes bit 0 of the device flags. Its purpose is unknown.
#define k_device_placement_copied_flag 8
#define k_device_placement_inoperable_flag 0x10
#define k_device_placement_group_flags_shift 2

#define k_device_flag_from_placement 1
#define k_device_inoperable_flag 2
#define k_device_scripted_position_flag 8
#define k_device_scripted_power_flag 0x10
#define k_device_position_motion_finished_flag 0x20
#define k_device_power_motion_finished_flag 0x40
#define k_device_force_update_flag 0x80
#define k_device_definition_position_wraps_flag 1

#define k_machine_lock_flags (k_machine_not_automatic_flag | k_machine_one_sided_flag | k_machine_one_sided_for_player_flag)

#define k_device_open_function_threshold 0.9f
#define k_real_epsilon 0.0001f
#define k_device_motion_epsilon 0.000001f

struct s_scenario_device_group
{
	byte unknown00[0x20];
	real initial_value;
	byte flags;
	byte unknown25[3];
};
CHECK_SIZE(s_scenario_device_group, 0x28);

// A tag is a resource stored in the map. Its type determines how to read the tag bytes.
// The device tag extends the object definition. Each effect reference can also name a sound.
struct s_device_definition
{
	byte unknown000[0x38];
	long model_tag_index;
	byte unknown03c[0xbc - 0x3c];
	byte flags_low;
	byte unknown0bd[3];
	real power_speed;
	real power_acceleration;
	real position_speed;
	real position_acceleration;
	real depowered_position_speed;
	real depowered_position_acceleration;
	byte unknown0d8[4];
	s_tag_reference opening_effect;
	s_tag_reference closing_effect;
	s_tag_reference opened_effect;
	s_tag_reference closed_effect;
	s_tag_reference power_off_effect;
	s_tag_reference power_on_effect;
	real delay_seconds;
	s_tag_reference delay_effect;
};
CHECK_OFFSET(s_device_definition, model_tag_index, 0x38);
CHECK_OFFSET(s_device_definition, flags_low, 0xbc);
CHECK_OFFSET(s_device_definition, power_speed, 0xc0);
CHECK_OFFSET(s_device_definition, power_acceleration, 0xc4);
CHECK_OFFSET(s_device_definition, position_speed, 0xc8);
CHECK_OFFSET(s_device_definition, position_acceleration, 0xcc);
CHECK_OFFSET(s_device_definition, depowered_position_speed, 0xd0);
CHECK_OFFSET(s_device_definition, depowered_position_acceleration, 0xd4);
CHECK_OFFSET(s_device_definition, opening_effect.tag_index, 0xe0);
CHECK_OFFSET(s_device_definition, closing_effect.tag_index, 0xe8);
CHECK_OFFSET(s_device_definition, opened_effect.tag_index, 0xf0);
CHECK_OFFSET(s_device_definition, closed_effect.tag_index, 0xf8);
CHECK_OFFSET(s_device_definition, power_off_effect.tag_index, 0x100);
CHECK_OFFSET(s_device_definition, power_on_effect.tag_index, 0x108);
CHECK_OFFSET(s_device_definition, delay_seconds, 0x10c);
CHECK_OFFSET(s_device_definition, delay_effect.tag_index, 0x114);

// Scripted motion uses fractions of the animation and velocities per second.
// The ramps are the parts of the motion that speed up and slow down.
// The update compares absolute travel against the two ramp boundaries.
struct s_device_motion
{
	real position;
	real velocity;
	real start;
	real target;
	real acceleration_boundary;
	real deceleration_boundary;
	real cruise_velocity;
	real duration;
};
CHECK_SIZE(s_device_motion, 0x20);

// The common object record comes first, so an object lookup also gives the start of the device.
// A group's target can differ from the current value while the device is moving.
// Scripted motions keep their own positions on the two animation channels.
struct s_device
{
	long definition_index;
	byte unknown004[8];
	long next_sibling_index;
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
	short previous_orientations_offset;
	byte unknown110[2];
	short orientations_offset;
	byte unknown114[0x12a - 0x114];
	short animation_state_offset;
	dword flags;
	long power_group_index;
	real power;
	real power_velocity;
	long position_group_index;
	real position;
	real position_velocity;
	short delay_ticks;
	byte unknown14a[2];
	s_device_motion position_motion;
	s_device_motion power_motion;
	c_animation_channel channels[k_device_channel_count];
};
CHECK_SIZE(s_device, 0x1cc);
CHECK_OFFSET(s_device, power_group_index, 0x130);
CHECK_OFFSET(s_device, position_group_index, 0x13c);
CHECK_OFFSET(s_device, channels, 0x18c);

struct s_device_iterator
{
	s_device *device;
	s_object_table_cursor iterator;
};

// Starts a walk limited to devices, including machines, controls and light fixtures.
static inline void device_iterator_new(s_device_iterator *iterator)
{
	object_iterator_new(&iterator->iterator, k_object_device_mask, 0);
}

// Returns true if the object walk found another device and stores it in the iterator.
static inline bool device_iterator_next(s_device_iterator *iterator)
{
	iterator->device = (s_device *)object_advance_walk(&iterator->iterator);
	return iterator->device != NULL;
}

#define DEVICE_GET(index) ((s_device *)OBJECT_DATUM_AT(index))

// Marks the group pool unavailable without releasing its storage.
static inline void data_make_invalid_inlined(s_record_pool *groups)
{
	groups->valid = false;
}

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

// Frees the device's private groups, clears both group references and resets both scripted motions.
// The device keeps its power and position velocities and both script durations.
// @retail 0x106680
void __stdcall device_release_groups(long device_index)
{
	s_device *device = DEVICE_GET(device_index);

	if (device->power_group_index != NONE && (DEVICE_GROUP_GET(device->power_group_index)->flags & k_device_group_private_flag))
		record_pool_release(g_device_groups.groups, device->power_group_index);
	device->power_group_index = NONE;

	if (device->position_group_index != NONE &&
		(DEVICE_GROUP_GET(device->position_group_index)->flags & k_device_group_private_flag))
		record_pool_release(g_device_groups.groups, device->position_group_index);
	device->position_group_index = NONE;
	device->position_motion.position = 0.0f;
	device->position_motion.velocity = 0.0f;
	device->position_motion.start = 0.0f;
	device->position_motion.target = 0.0f;
	device->position_motion.cruise_velocity = 0.0f;
	device->position_motion.acceleration_boundary = 0.0f;
	device->position_motion.deceleration_boundary = 0.0f;
	device->power_motion.position = 0.0f;
	device->power_motion.velocity = 0.0f;
	device->power_motion.start = 0.0f;
	device->power_motion.target = 0.0f;
	device->power_motion.cruise_velocity = 0.0f;
	device->power_motion.acceleration_boundary = 0.0f;
	device->power_motion.deceleration_boundary = 0.0f;
}

// Clears group references, resets animations and stops scripted motion. Always returns true.
// device_apply_scenario_placement later takes the initial power and position from the groups.
// @retail 0x106510
bool __stdcall device_reset_on_creation(long device_index, long placement, long out_of_memory_address)
{
	s_device *device = DEVICE_GET(device_index);

	device->position_group_index = NONE;
	device->power_group_index = NONE;
	device->channels[_device_channel_position].reset();
	device->channels[_device_channel_power].reset();
	device->position_motion.position = 0.0f;
	device->position_motion.velocity = 0.0f;
	device->position_motion.start = 0.0f;
	device->position_motion.target = 0.0f;
	device->position_motion.cruise_velocity = 0.0f;
	device->position_motion.acceleration_boundary = 0.0f;
	device->position_motion.deceleration_boundary = 0.0f;
	device->power_motion.position = 0.0f;
	device->power_motion.velocity = 0.0f;
	device->power_motion.start = 0.0f;
	device->power_motion.target = 0.0f;
	device->power_motion.cruise_velocity = 0.0f;
	device->power_motion.acceleration_boundary = 0.0f;
	device->power_motion.deceleration_boundary = 0.0f;
	return true;
}

// Removes the device's group references and frees only its private groups.
// @retail 0x106780
void __stdcall device_on_removal(long device_index)
{
	device_release_groups(device_index);
}

// Returns the group for an index in the scenario, or NONE if it is out of range or a private group.
// The scenario index doubles as a pool slot. data_datum_index does not check whether it is occupied.
// @retail 0x1070d0
long device_group_from_scenario_index(short group_index)
{
	long result = NONE;
	long pinned = group_index < 0 ? 0 :
		(group_index > g_scenario->device_group_count - 1 ?
			g_scenario->device_group_count - 1 : group_index);

	if (pinned == group_index)
	{
		result = data_datum_index(g_device_groups.groups, group_index);
		if (DEVICE_GROUP_GET(result)->flags & k_device_group_private_flag)
			result = NONE;
	}
	return result;
}

// Sets the group and its devices at once, clamped to [0, 1]. Clears matching velocities.
// Leaves scripted motion alone and bypasses the single-change limit without using or resetting it.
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

			if (device->power_group_index == group_index)
			{
				device_mark_moved(iterator.iterator.object_index);
				device->power = value;
				device->power_velocity = 0.0f;
				object_wake_with_parents(iterator.iterator.object_index);
			}
			if (device->position_group_index == group_index)
			{
				device_mark_moved(iterator.iterator.object_index);
				device->position = value;
				device->position_velocity = 0.0f;
				object_wake_with_parents(iterator.iterator.object_index);
			}
		}
	}
}

// Plays an effect or sound on the device. Ignores NONE and other kinds of tags.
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
		// This lookup takes the tag slot as a signed short.
		switch (g_tag_instances[(short)tag_index].group_tag)
		{
		case _tag_code_effect:
			effect_start_at_object_position(object_index, &owner, device->position, tag_index, device->power, NULL, NULL);
			break;
		case _tag_code_sound:
			sound_play_on_node(object_index, NONE, g_real_math_origin3d, g_real_math_forward3d, 1.0f, tag_index);
			break;
		}
	}
}

// Requests a new target, clamped to [0, 1], for all devices of a group and returns true if the group accepts it.
// NONE returns false.
// The group rejects an unchanged target. A single-change group rejects further requests until reset
// or until its limit is set again. Acceptance triggers effects and network checks without waiting for motion.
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

		if (group->value != value &&
			(!(group->flags & k_device_group_single_change_flag) || !(group->flags & k_device_group_changed_flag)))
		{
			group->flags |= k_device_group_changed_flag;
			group->value = value;
			result = true;

			s_device_iterator iterator;
			device_iterator_new(&iterator);
			while (device_iterator_next(&iterator))
			{
				s_device *device = iterator.device;
				s_device_definition *definition = (s_device_definition *)g_tag_instances[device->definition_index & k_tag_index_mask].bytes;

				// The power target selects the effect even if the device is still powering up or down.
				if (device->power_group_index == group_index)
				{
					device_play_effect(iterator.iterator.object_index, value > 0.0f ?
						definition->power_on_effect.tag_index : definition->power_off_effect.tag_index);
					object_wake_with_parents(iterator.iterator.object_index);
				}
				if (device->position_group_index == group_index)
				{
					// The distributed host marks the group target for synchronization on locally owned
					// simulation entities (network records). Current position has a separate flag.
					// Look the object up again for the synchronization check.
					s_device *object = DEVICE_GET(iterator.iterator.object_index);
					if (object->synchronization_index != NONE)
						simulation_entity_mark_changed(object->synchronization_index, k_device_group_flag);
					object_wake_with_parents(iterator.iterator.object_index);
				}
			}
		}
	}
	return result;
}

// Requests a new position and returns true if the position group accepts a new target.
// Wakes the device even if the group refuses the request.
// @retail 0x107140
bool device_request_position(long device_index, real value)
{
	bool result = false;

	if (device_index != NONE)
	{
		s_device *device = DEVICE_GET(device_index);
		if (device->position_group_index != NONE)
			result = device_group_request_value(device->position_group_index, value);
		object_wake_with_parents(device_index);
	}
	return result;
}

// Sets device power immediately and requests the same value from the power group. Only the group clamps it.
// @retail 0x107190
void device_switch_power(long device_index, real value)
{
	if (device_index != NONE)
	{
		s_device *device = DEVICE_GET(device_index);
		device_mark_moved(device_index);
		device->power = value;
		object_wake_with_parents(device_index);
		device_group_request_value(device->power_group_index, value);
	}
}

// Restores each group and its devices to the clamped initial value and lets it change again.
// @retail 0x1073c0
void device_groups_reset(void)
{
	s_record_pool_iterator iterator;
	s_device_group *group;

	iterator.data = g_device_groups.groups;
	iterator.index = NONE;
	while ((group = (s_device_group *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		device_group_snap_value(iterator.datum_index, group->initial_value);
		group->flags &= ~k_device_group_changed_flag;
	}
}

// Marks every device in the object tree as moved. Wakes sleeping devices and their parents.
// @retail 0x107520
void __stdcall device_mark_moved(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

	if ((1 << object->object_type) & k_object_device_mask)
	{
		((s_device *)object)->flags |= k_device_moved_flag;
		object_wake_with_parents(object_index);
	}
	for (long child_index = object->first_child_index; child_index != NONE;
		child_index = OBJECT_DATUM_AT(child_index)->next_sibling_index)
		device_mark_moved(child_index);
}

// Sets whether the group accepts only one target change, forgets earlier changes and wakes its devices.
// Immediate changes bypass the limit.
// @retail 0x107630
void device_group_set_single_change(long group_index, bool single_change)
{
	if (group_index != NONE)
	{
		s_device_group *group = DEVICE_GROUP_GET(group_index);

		if (single_change)
			group->flags |= k_device_group_single_change_flag;
		else
			group->flags &= ~k_device_group_single_change_flag;
		group->flags &= ~k_device_group_changed_flag;

		s_device_iterator iterator;
		device_iterator_new(&iterator);
		while (device_iterator_next(&iterator))
		{
			s_device *device = iterator.device;

			if (device->power_group_index == group_index)
				object_wake_with_parents(iterator.iterator.object_index);
			if (device->position_group_index == group_index)
				object_wake_with_parents(iterator.iterator.object_index);
		}
	}
}

// Returns true if the device allows operation, has a position group with no spent single change
// and targets full power, even while powering up. A device with a position group needs a valid power group.
// @retail 0x107870
bool device_can_be_operated(long device_index)
{
	s_device *device = DEVICE_GET(device_index);
	bool result = false;

	if (device->position_group_index != NONE)
	{
		s_device_group *position_group = DEVICE_GROUP_GET(device->position_group_index);
		s_device_group *power_group = DEVICE_GROUP_GET(device->power_group_index);
		bool active = true;

		if ((position_group->flags & k_device_group_single_change_flag) && (position_group->flags & k_device_group_changed_flag))
			active = false;
		if (device->flags & k_device_inoperable_flag)
			active = false;
		result = power_group->value != 1.0f ? false : active;
	}
	return result;
}

// Creates groups in scenario order with their starting values and single-change limits.
// A failed allocation skips that entry. Later lookups rely on each group occupying its numbered slot.
// @retail 0x107a30
void device_groups_create_from_scenario(void)
{
	s_loaded_scenario *scenario = g_scenario;

	for (long i = 0; i < scenario->device_group_count; i++)
	{
		s_scenario_device_group *scenario_group = &scenario->device_groups[i];
		word flags = 0;
		real value;

		if (scenario_group->flags & k_scenario_device_group_single_change_flag)
			flags = k_device_group_single_change_flag;
		value = scenario_group->initial_value;

		long group_index = record_pool_allocate(g_device_groups.groups);
		if (group_index != NONE)
		{
			s_device_group *group = DEVICE_GROUP_GET(group_index);
			group->value = value;
			group->initial_value = value;
			group->flags = flags;
		}
	}
}

// Controls store their own flags immediately after the device.
struct s_control
{
	byte unknown000[sizeof(s_device)];
	byte control_flags;
};

// Returns true if the control allows use from the given viewing direction.
// Only a one-sided control blocks use, and only when the view direction has a positive dot product
// with the marker's forward axis.
// The marker can come from a parent. A missing control or marker passes.
// @retail 0x1078f0
bool control_is_usable_from_direction(long control_index, vector3f const *direction)
{
	s_control *control = (s_control *)object_try_get(control_index, k_object_control_flag);
	s_object_marker marker;
	bool result = true;

	if (control && !(control->control_flags & k_control_usable_from_both_sides_flag))
	{
		if (object_find_markers(control_index, _marker_control_facing, &marker, 1, false) == 1 &&
			dot3f(direction, &marker.matrix.forward) > 0.0f)
		{
			result = false;
		}
	}
	return result;
}

// Returns true if the channel has both an animation graph index and an animation index.
// The graph lists available animations and can inherit the clip from another graph.
// The position group update uses this test. The original compiler keeps the power group's
// equivalent test as a separate call to animation_channel_has_animation.
PRIVATE inline bool device_channel_valid(c_animation_channel const *channel)
{
	return channel->graph_tag_index != NONE && channel->animation_id.index != NONE;
}

// Returns the duration of one game tick in seconds.
PRIVATE inline real device_tick_length()
{
	return g_game_time_globals->seconds_per_tick;
}

// Samples the device's animations into the transforms of the selected nodes.
// Applies position first so the power animation can modify the resulting pose.
PRIVATE __forceinline void device_channels_sample(long device_index, s_device *device, void const *render_model,
	dword const *node_mask, long node_count, real_quaternion_transform *transforms)
{
	if (device->animation_state_offset != NONE)
	{
		if (device_channel_valid(&device->channels[_device_channel_position]))
			device->channels[_device_channel_position].sample(render_model, 1.0f, node_mask, node_count,
				transforms, 0, device_index);
		if (device_channel_valid(&device->channels[_device_channel_power]))
			device->channels[_device_channel_power].sample(render_model, 1.0f, node_mask, node_count,
				transforms, 0, device_index);
	}
}

// Samples each assigned device animation into the selected node orientations.
// Requires a model with a render model and a device with animation state.
// @retail 0x107000
void __stdcall device_adjust_node_orientations(long device_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	s_device *device = DEVICE_GET(device_index);
	s_device_definition *definition = (s_device_definition *)g_tag_instances[device->definition_index & k_tag_index_mask].bytes;

	if (definition->model_tag_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;

		if (model->render_model_index != NONE)
		{
			void const *render_model = g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
			device_channels_sample(device_index, device, render_model, node_mask, node_count, transforms);
		}
	}
}

// Placement flags set private groups' starting values and the private position group's change limit.
struct s_device_placement
{
	byte unknown00[0x34];
	short power_group_index;
	short position_group_index;
	dword flags;
};

bool device_play_position_animation(long name, long device_index);
bool device_play_power_animation(long name, long device_index);

// Sets a placed device's groups, values and flags and tries to start its default animations.
// Both group lookups or allocations must succeed. The device keeps its groups even if playback fails.
// @retail 0x1076e0
void __stdcall device_apply_scenario_placement(long device_index, s_device_placement const *placement)
{
	s_device *device = DEVICE_GET(device_index);

	// Allocate a private power group when the map supplies none.
	if (placement->power_group_index == NONE)
	{
		real value = (placement->flags & k_device_placement_initially_unpowered_flag) ? 0.0f : 1.0f;
		long group_index = record_pool_allocate(g_device_groups.groups);

		if (group_index != NONE)
		{
			s_device_group *group = DEVICE_GROUP_GET(group_index);

			group->value = value;
			group->initial_value = value;
			group->flags = k_device_group_private_flag;
		}
		device->power_group_index = group_index;
	}
	else
	{
		device->power_group_index = device_group_from_scenario_index(placement->power_group_index);
	}

	// A private position group also inherits the placement's single-change limit.
	// The right shift moves that placement bit onto k_device_group_single_change_flag.
	// The private flag is shifted left first, so the right shift puts it back in its place.
	if (placement->position_group_index == NONE)
	{
		real value = (placement->flags & k_device_placement_initially_open_flag) ? 1.0f : 0.0f;
		dword flags = ((placement->flags & k_device_placement_single_change_flag) |
			(k_device_group_private_flag << k_device_placement_group_flags_shift)) >> k_device_placement_group_flags_shift;
		long group_index = record_pool_allocate(g_device_groups.groups);

		if (group_index != NONE)
		{
			s_device_group *group = DEVICE_GROUP_GET(group_index);

			group->value = value;
			group->initial_value = value;
			group->flags = flags;
		}
		device->position_group_index = group_index;
	}
	else
	{
		device->position_group_index = device_group_from_scenario_index(placement->position_group_index);
	}

	// Both values start at their targets. The forced update requests a position update even at rest.
	// The power animation waits for a power change.
	device->power = DEVICE_GROUP_GET(device->power_group_index)->value;
	device->position = DEVICE_GROUP_GET(device->position_group_index)->value;
	if (placement->flags & k_device_placement_copied_flag)
		device->flags |= k_device_flag_from_placement;
	if (placement->flags & k_device_placement_inoperable_flag)
		device->flags |= k_device_inoperable_flag;
	device_play_position_animation(_device_string_position, device_index);
	device_play_power_animation(_device_string_power, device_index);
	device->flags |= k_device_force_update_flag;
}

// Machine flags follow the common device data.
struct s_device_machine_view
{
	byte unknown000[sizeof(s_device)];
	dword flags;
};

// Supplies one of the device's values by name, for effects and sounds, and returns true if it knows the name.
// Clamps the value to 0 through 1 and sets active if the value is positive.
// Unknown names return false and leave both outputs alone.
// @retail 0x106d70
bool __stdcall device_export_function(long device_index, long name, real *value, bool *active)
{
	s_device *device = DEVICE_GET(device_index);
	s_device_definition *definition = (s_device_definition *)g_tag_instances[device->definition_index & k_tag_index_mask].bytes;
	bool result = true;
	real function_value = 0.0f;

	switch (name)
	{
	// Elapsed fraction of the opening delay.
	case _device_function_delay_fraction:
		if (definition->delay_seconds > 0.0f)
			function_value = device_tick_length() / definition->delay_seconds * (real)device->delay_ticks;
		break;
	case _device_string_power:
		function_value = device->power;
		break;

	// This signal stays on while the position is at or below the open threshold.
	case _device_function_at_or_below_open_threshold:
		function_value = (real)(device->position <= k_device_open_function_threshold);
		break;

	// Zero power sets this signal. For machines with a position group, any flag in k_machine_lock_flags
	// or a spent single change also sets it.
	case _device_function_locked:
		if (device->power == 0.0f)
			function_value = 1.0f;
		if (device->type == _object_kind_machine && device->position_group_index != NONE)
		{
			s_device_group *group = DEVICE_GROUP_GET(device->position_group_index);
			dword machine_flags = ((s_device_machine_view *)device)->flags;

			if (machine_flags & k_machine_lock_flags)
				function_value = 1.0f;
			if (group->flags & k_device_group_single_change_flag)
			{
				// Written this way to match the original's code. An accepted request sets the changed flag.
				// Snapping the group leaves that flag alone.
				word flags = group->flags;
				word const &saved_flags = flags;

				if ((saved_flags & k_device_group_changed_flag) && (group->flags & k_device_group_changed_flag))
					function_value = 1.0f;
			}
			// On these machines full opening or the override clears the signal even at zero power.
			if (device->position == 1.0f || (machine_flags & k_machine_lock_override_flag))
			{
				function_value = 0.0f;
				break;
			}
		}
		break;
	case _device_string_position:
		function_value = device->position;
		break;

	// Rate of power change relative to the definition's power speed.
	case _device_function_power_speed_ratio:
		if (device->power_velocity != 0.0f)
		{
			function_value = 0.0f;
			if (definition->power_speed != 0.0f)
				function_value = (real)fabs(device->power_velocity) / definition->power_speed;
		}
		break;

	// Position speed is relative to the script's cruise speed or the tag's position speed.
	// A divisor smaller than k_real_epsilon in magnitude gives zero, as does a finished script
	// even if the last tick left a nonzero position velocity.
	case _device_function_position_speed_ratio:
		if (device->position_velocity != 0.0f)
		{
			function_value = 0.0f;
			if (device->flags & k_device_scripted_position_flag)
			{
				if (!(device->flags & k_device_position_motion_finished_flag) &&
					!(k_real_epsilon > fabs(device->position_motion.cruise_velocity)))
					function_value = (real)fabs(device->position_velocity) / (real)fabs(device->position_motion.cruise_velocity);
			}
			else if (!(k_real_epsilon > fabs(definition->position_speed)))
			{
				function_value = (real)fabs(device->position_velocity) / definition->position_speed;
			}
		}
		break;
	default:
		result = false;
		break;
	}
	if (result)
	{
		function_value = CLAMP_TO_RANGE(function_value, 0.0f, 1.0f);
		*value = function_value;
		*active = function_value > 0.0f;
	}
	return result;
}

bool __stdcall device_advance_tick(long device_index);

// The table of callbacks through which the object system runs every device. g_object_type_device fills it in.
// In this layout the placement and orientation callbacks have typed arguments.
// The hierarchy runs the base object's callbacks first. The other slots follow
// s_object_type_definition in object_dispatch.h and are NULL where the device has no callback.
struct s_device_type_definition
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	long scenario_palette_offset_and_datum_size;
	void (*initialize)(void);
	void (*dispose)(void);
	void (*map_begin)(void);
	void (*map_end)(void);
	void (__stdcall *on_structure_loaded)(long object_index);
	void (__stdcall *on_structure_unloading)(long object_index);
	void (__stdcall *adjust_placement)(void *placement);
	bool (__stdcall *create)(long, long, long);
	void (__stdcall *place)(long, s_device_placement const *);
	void (__stdcall *release_groups)(long);
	void *finish_creation;
	void (__stdcall *remove_object)(long);
	bool (__stdcall *update)(long);
	void (__stdcall *late_update)(long object_index);
	bool (__stdcall *test_cluster_visibility)(long object_index, long clusters, long visible);
	bool (__stdcall *query_function_value)(long, long, real *, bool *);
	void (__stdcall *attach_simulation_entity)(long object_index);
	void (__stdcall *detach_simulation_entity)(long object_index);
	void (__stdcall *on_object_removed)(long object_index, long deleted_object_index);
	void (__stdcall *on_player_removed)(long object_index, long player_index);
	void (__stdcall *unknown_callback_60)(long, long, long);
	bool (__stdcall *on_parent_destroyed)(long object_index);
	void (__stdcall *adjust_move)(long object_index, long position, long forward, long up);
	void (__stdcall *adjust_node_orientations)(long, dword const *, long, real_quaternion_transform *);
	void (__stdcall *adjust_root_matrix)(long object_index, long matrices);
	void (__stdcall *adjust_node_matrices)(long object_index, long node_count, long nodes);
	void (__stdcall *on_physics_detached)(long object_index);
	void (__stdcall *on_sound_started)(long object_index, long sound_tag_index, long sound_index);
	void (__stdcall *ignore_argument)(dword);
	void *type_hierarchy[k_object_type_hierarchy_size];
	s_object_type_definition *next;
};
CHECK_SIZE(s_device_type_definition, 0xc8);
CHECK_OFFSET(s_device_type_definition, release_groups, 0x34);
CHECK_OFFSET(s_device_type_definition, type_hierarchy, 0x84);
CHECK_OFFSET(s_device_type_definition, next, 0xc4);

s_device_type_definition g_object_type_device =
{
	"device",
	_tag_code_device,
	sizeof(s_device),
	NONE,
	NONE,
	device_groups_initialize,
	device_groups_dispose,
	device_groups_open_for_map,
	device_groups_close_with_map,
	NULL, NULL, NULL,
	device_reset_on_creation,
	device_apply_scenario_placement,
	device_release_groups,
	0,
	device_on_removal,
	device_advance_tick,
	NULL, NULL,
	device_export_function,
	NULL, NULL, NULL, NULL, NULL, NULL, NULL,
	device_adjust_node_orientations,
	NULL, NULL, NULL, NULL,
	callback_ignore_argument,
	{ &g_object_type_base, &g_object_type_device }
};

// Passes a unit's touch on to the device when it is a control.
// @retail 0x107840
void device_touched_by_unit(long device_index, long unit_index)
{
	if (DEVICE_GET(device_index)->type == _object_kind_control)
		control_touched_by_unit(device_index, unit_index);
}

// Returns true if the device has animation state.
// This test stays inline here. Changing position animations calls object_has_animation_state instead.
PRIVATE inline bool device_has_animation_state(long device_index)
{
	return DEVICE_GET(device_index)->animation_state_offset != NONE;
}

// Returns the animation state at the byte offset stored in the device.
PRIVATE inline s_animation_state *device_get_animation_state(s_device *device)
{
	return (s_animation_state *)((byte *)device + device->animation_state_offset);
}

// Returns true if the named animation or an overlay of that name starts on the selected channel.
// An overlay applies to an existing pose. If the animation fails to start, try an overlay set
// of the same name for the current stance, weapon class and weapon type, allowing "any".
PRIVATE __forceinline bool device_channel_play(long name, long device_index, short channel_index)
{
	bool result = false;

	if (device_index != NONE && device_has_animation_state(device_index))
	{
		s_device *device = DEVICE_GET(device_index);
		s_animation_state *state = device_get_animation_state(device);
		c_animation_channel *channel = &device->channels[channel_index];

		result = state->channel_play_named(channel, name, k_channel_interpolates_flag);
		if (!result)
			result = state->overlay_play_for_class(channel, k_channel_interpolates_flag,
				_string_id_current, _string_id_current, name);
		object_wake_with_parents(device_index);
	}
	return result;
}

// Starts the named animation or its overlay on the position channel and returns true on success.
// @retail 0x1086e0
bool device_play_position_animation(long name, long device_index)
{
	return device_channel_play(name, device_index, _device_channel_position);
}

// Starts the named animation or its overlay on the power channel and returns true on success.
// @retail 0x1087c0
bool device_play_power_animation(long name, long device_index)
{
	return device_channel_play(name, device_index, _device_channel_power);
}

// Starts the requested power animation for a script. If it starts, enables scripted power and returns true.
// Otherwise tries the default power animation and disables scripted power, returning false
// even if the default starts. Without a device and animation state, does nothing and returns false.
// @retail 0x108530
bool device_change_power_animation(long device_index, long name)
{
	bool result = false;

	if (device_index != NONE && object_try_get(device_index, k_object_device_mask))
	{
		s_device *device = DEVICE_GET(device_index);

		if (device->animation_state_offset != NONE)
		{
			device->power_motion.position = 0.0f;
			device->power_motion.velocity = 0.0f;
			device->power_motion.start = 0.0f;
			device->power_motion.target = 0.0f;
			device->power_motion.cruise_velocity = 0.0f;
			device->power_motion.acceleration_boundary = 0.0f;
			device->power_motion.deceleration_boundary = 0.0f;
			result = device_play_power_animation(name, device_index);
			if (!result)
				device_play_power_animation(_device_string_power, device_index);
			object_wake_with_parents(device_index);
			if (result)
				device->flags |= k_device_scripted_power_flag;
			else
				device->flags &= ~k_device_scripted_power_flag;
		}
	}
	return result;
}

// Sets up scripted motion between two positions clamped to [0, 1].
// The duration in seconds sets the cruise velocity. Ramp-up gets first use of that time.
// Distance traveled determines when the ramps apply, so actual travel time can vary.
// A negligible duration or distance puts the motion at its target at once.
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

	real position = CLAMP_TO_RANGE(motion->position, 0.0f, 1.0f);
	target = CLAMP_TO_RANGE(target, 0.0f, 1.0f);

	real delta = target - position;

	// Default to snapping straight to the target when duration or displacement is negligible.
	motion->position = target;
	motion->start = target;
	motion->target = target;
	motion->acceleration_boundary = 0.0f;
	motion->deceleration_boundary = 0.0f;
	motion->velocity = 0.0f;
	motion->cruise_velocity = 0.0f;
	motion->duration = duration;
	if (!(k_real_epsilon > (real)fabs(duration)))
	{
		if (!(k_device_motion_epsilon > (real)fabs(delta)))
		{
			real distance = (real)fabs(delta);
			motion->position = position;
			motion->start = position;
			motion->target = target;
			motion->acceleration_boundary = 0.0f;
			motion->deceleration_boundary = distance;
			motion->velocity = initial_velocity;
			motion->cruise_velocity = 0.0f;

			// Each ramp contributes half its time at cruise speed and half at its endpoint speed.
			real half_ramp_up_time = ramp_up_time * 0.5f;
			real half_ramp_down_time = ramp_down_time * 0.5f;
			real effective_cruise_time = duration - ramp_up_time - ramp_down_time + half_ramp_up_time + half_ramp_down_time;
			if (effective_cruise_time != 0.0f)
			{
				motion->cruise_velocity = (delta - half_ramp_up_time * initial_velocity - half_ramp_down_time * final_velocity) /
					effective_cruise_time;
			}
			else
			{
				motion->cruise_velocity = delta / duration;
			}

			// As in the original, decreasing motion with zero endpoint velocities skips both ramps.
			// Each nonzero ramp has negative displacement, so acceleration ends before zero and braking
			// starts beyond the target. The update compares both boundaries with absolute distance traveled.
			if (ramp_up_time > 0.0f)
			{
				real acceleration = (motion->cruise_velocity - initial_velocity) / ramp_up_time;

				if (acceleration != 0.0f)
				{
					motion->acceleration_boundary = (motion->cruise_velocity * motion->cruise_velocity -
						initial_velocity * initial_velocity) /
						(acceleration * 2.0f);
				}
			}
			if (ramp_down_time > 0.0f)
			{
				real deceleration = (final_velocity - motion->cruise_velocity) / ramp_down_time;

				if (deceleration != 0.0f)
				{
					motion->deceleration_boundary = distance - (final_velocity * final_velocity -
						motion->cruise_velocity * motion->cruise_velocity) / (deceleration * 2.0f);
				}
			}
		}
	}
}

// Starts motion toward the target on a device's scripted position channel.
// The script can carry the previous velocity into the new motion.
// @retail 0x108600
void device_position_motion_start(long device_index, real target, real duration, real ramp_up_time, real ramp_down_time,
	bool keep_velocity)
{
	if (device_index != NONE)
	{
		s_device *device = (s_device *)object_try_get(device_index, k_object_device_mask);

		if (device && (device->flags & k_device_scripted_position_flag))
		{
			device->flags &= ~k_device_position_motion_finished_flag;
			device_motion_start(&device->position_motion, target, duration, ramp_up_time, ramp_down_time, 0.0f,
				keep_velocity ? device->position_motion.velocity : 0.0f);
			object_wake_with_parents(device_index);
		}
	}
}

// Starts motion toward the target on a device's scripted power channel.
// Does nothing unless device_change_power_animation has given a script control of the channel.
// The ramps are computed for a start and an end at rest. The last step can still leave a nonzero velocity.
// @retail 0x108670
void device_power_motion_start(long device_index, real target, real duration, real ramp_up_time, real ramp_down_time)
{
	if (device_index != NONE)
	{
		s_device *device = (s_device *)object_try_get(device_index, k_object_device_mask);

		if (device && (device->flags & k_device_scripted_power_flag))
		{
			device->flags &= ~k_device_power_motion_finished_flag;
			// Keep the second lookup here for the original compiler.
			device_motion_start(&DEVICE_GET(device_index)->power_motion, target, duration, ramp_up_time,
				ramp_down_time, 0.0f, 0.0f);
			object_wake_with_parents(device_index);
		}
	}
}

// Returns the squared displacement between two samples of the animation.
PRIVATE inline real device_translation_distance_squared(point3f const *first, point3f const *second)
{
	vector3f difference;
	difference.i = first->x - second->x;
	difference.j = first->y - second->y;
	difference.k = first->z - second->z;
	return difference.k * difference.k + difference.j * difference.j + difference.i * difference.i;
}

// Starts the requested animation for a script and returns true if it takes control of the device's position.
// Success suspends both group updates. blend_seconds requests a transition from the stored pose.
// Without a device, model, render model or animation state, nothing changes and the call returns false.
// If playback fails, the device tries the default, clears scripted position and returns false either way.
// @retail 0x107ed0
bool __stdcall device_change_position_animation(long device_index, long animation_name, real blend_seconds)
{
	bool result = false;
	if (device_index != NONE)
	{
		s_device *device = (s_device *)object_try_get(device_index, k_object_device_mask);
		if (device)
		{
			// Require a render model before switching. animation_matrix_get ignores the model argument.
			s_device_definition *definition = (s_device_definition *)g_tag_instances[device->definition_index & k_tag_index_mask].bytes;
			if (definition->model_tag_index != NONE)
			{
				s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
				if (model->render_model_index != NONE)
				{
					long render_model = (long)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
					if (object_has_animation_state(device_index))
					{
						s_animation_state *state = device_get_animation_state(device);
						bool had_scripted_position = false;
						real speed = 0.0f;
						transform4x3f original;
						transform4x3f adjusted;
						transform4x3f sample_transform;

						// Save the current transform and sample any scripted position animation.
						matrix4x3_from_position_and_axes(&original, &device->transform_origin, &device->forward, &device->up);
						adjusted = original;
						if (device->flags & k_device_scripted_position_flag)
						{
							transform4x3f current_sample;
							c_animation_in_graph animation = device->channels[_device_channel_position].animation_id;
							// Written this way to match the original's code. The root samples take time in seconds.
							real time = (real)(device->channels[_device_channel_position].frame_position *
								(1.0f / k_animation_frames_per_second));
							state->animation_matrix_get(animation, 0.0f, render_model, &sample_transform);
							state->animation_matrix_get(animation, time, render_model, &current_sample);

							// Use the node transform if present, otherwise apply the motion since frame zero.
							long node = state->node_find(_device_position_node);
							if (node != NONE)
							{
								adjusted = *object_node_transform(device_index, (short)node);
							}
							else
							{
								transform4x3f inverse;
								transform4x3f relative;
								matrix4x3_invert(&sample_transform, &inverse);
								matrix4x3_concatenate(&current_sample, &inverse, &relative);
								matrix4x3_concatenate(&adjusted, &relative, &adjusted);
							}
							had_scripted_position = true;

							// Measure translation over one tick of animation time for the next animation.
							real step = device_tick_length();
							if (step > 0.0f && time - step > 0.0f)
							{
								state->animation_matrix_get(animation, time - step, render_model, &sample_transform);
								real distance_squared = device_translation_distance_squared(
									&current_sample.position, &sample_transform.position);
								if (distance_squared > 0.0f)
									speed = (real)sqrt(distance_squared) / step;
							}
						}

						// Reset motion for frame zero, keeping the duration and finished flag.
						device->position_motion.position = 0.0f;
						device->position_motion.velocity = 0.0f;
						device->position_motion.start = 0.0f;
						device->position_motion.target = 0.0f;
						device->position_motion.cruise_velocity = 0.0f;
						device->position_motion.acceleration_boundary = 0.0f;
						device->position_motion.deceleration_boundary = 0.0f;
						device->position = 0.0f;
						device->position_velocity = 0.0f;

						// An unattached device follows the old scripted pose if any position or axis component
						// differs by at least k_real_epsilon. Both stored poses stay fixed in world space.
						if (had_scripted_position && device->parent_index == NONE)
						{
							vector3f forward = adjusted.forward;
							vector3f up = adjusted.up;
							vector3f_normalize_get_length(&forward);
							vector3f_normalize_get_length(&up);
							if (!(fabs(original.position.x - adjusted.position.x) < k_real_epsilon &&
								fabs(original.position.y - adjusted.position.y) < k_real_epsilon &&
								fabs(original.position.z - adjusted.position.z) < k_real_epsilon &&
								fabs(original.forward.i - forward.i) < k_real_epsilon &&
								fabs(original.forward.j - forward.j) < k_real_epsilon &&
								fabs(original.forward.k - forward.k) < k_real_epsilon &&
								fabs(original.up.i - up.i) < k_real_epsilon &&
								fabs(original.up.j - up.j) < k_real_epsilon &&
								fabs(original.up.k - up.k) < k_real_epsilon))
							{
								object_set_position_and_axes(device_index, &adjusted.position, &forward, &up, NULL, false);
								if (object_stores_pose(device_index))
								{
									// The two offsets locate variable-length arrays. The first node is the root of each pose.
									s_device *object = DEVICE_GET(device_index);
									real_quaternion_transform *current_root_orientation =
										(real_quaternion_transform *)((byte *)object + object->orientations_offset);
									real_quaternion_transform *blend_root_orientation =
										(real_quaternion_transform *)((byte *)object + object->previous_orientations_offset);
									real_quaternion_transform orientation;
									// The pose and animation types store the same rotation, position and scale.
									orientation_from_matrix4x3(&original, (rigid_transform_scaled *)&orientation);
									// Take both roots from the old object space into world space.
									quaternion_transform_multiply(&orientation,
										current_root_orientation, current_root_orientation);
									quaternion_transform_multiply(&orientation,
										blend_root_orientation, blend_root_orientation);

									// Express those same world poses in the new object space.
									transform4x3f current;
									transform4x3f current_inverse;
									matrix4x3_from_position_and_axes(&current, &device->transform_origin,
										&device->forward, &device->up);
									matrix4x3_invert(&current, &current_inverse);
									orientation_from_matrix4x3(&current_inverse, (rigid_transform_scaled *)&orientation);
									quaternion_transform_multiply(&orientation,
										current_root_orientation, current_root_orientation);
									quaternion_transform_multiply(&orientation,
										blend_root_orientation, blend_root_orientation);
								}
							}
						}

						// A blend eases the stored pose into the new one. A blend with more time left continues.
						// An accepted duration that rounds to one tick or less disables blending.
						if (blend_seconds > 0.0f && object_stores_pose(device_index))
							object_blend_node_orientations(device_index, blend_seconds);

						// Only the requested animation can inherit speed from the old script, even on an attached device.
						// To measure the new animation's displacement, reuse original and sample_transform
						// for its first and last root samples.
						result = device_play_position_animation(animation_name, device_index);
						if (!result)
						{
							device_play_position_animation(_device_string_position, device_index);
						}
						else if (speed > 0.0f)
						{
							c_animation_in_graph animation = device->channels[_device_channel_position].animation_id;
							real duration = device->channels[_device_channel_position].get_duration();
							if (duration > 0.0f)
							{
								state->animation_matrix_get(animation, 0.0f, render_model, &original);
								state->animation_matrix_get(animation, duration, render_model, &sample_transform);
								real distance_squared = device_translation_distance_squared(
									&sample_transform.position, &original.position);
								if (distance_squared > 0.0f)
									// The original multiplies the old speed by the distance between the new endpoints.
									// Speed is distance per second. A velocity in fractions of the animation per second
									// would need a division.
									device->position_motion.velocity = (real)sqrt(distance_squared) * speed;
							}
						}

						// Refresh the pose. Only the requested animation enables scripted position.
						// On failure, position can follow its group again if it has one.
						object_wake_with_parents(device_index);
						object_refresh_nodes_and_bounds(device_index);
						device->flags |= k_device_moved_flag;
						if (result)
							device->flags |= k_device_scripted_position_flag;
						else
							device->flags &= ~k_device_scripted_position_flag;
					}
				}
			}
		}
	}
	return result;
}

// Returns the sign of the distance left to the target, zero at the target.
PRIVATE inline long device_motion_sign(real value)
{
	return value != 0.0f ? (value < 0.0f ? -1 : 1) : 0;
}

// Advances scripted motion and animation one tick. Returns true on starting within
// k_device_motion_epsilon of the target, reaching it or crossing it. Snaps to it and keeps velocity.
// Optional out_position gets the new position. Without an animation, leaves motion unchanged,
// writes fallback_position if requested and returns false.
// @retail 0x107cc0
bool device_motion_update(long device_index, s_device_motion *motion, s_animation_state *state,
	c_animation_channel *channel, real fallback_position, real *out_position)
{
	s_device *device = DEVICE_GET(device_index);
	bool result = false;
	real current = fallback_position;

	// The two checks from device_channel_valid stay inline here as in the original.
	if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
	{
		real remaining = motion->target - motion->position;
		real distance = (real)fabs(motion->position - motion->start);
		real absolute_remaining = (real)fabs(remaining);

		// Each ramp uses the distance left in that part of the motion to compute this tick's acceleration.
		if (!(absolute_remaining < k_device_motion_epsilon))
		{
			real step = device_tick_length();
			if (distance < motion->acceleration_boundary)
			{
				distance = motion->acceleration_boundary - distance;
				if (!(fabs(distance) < k_device_motion_epsilon))
					motion->velocity += (motion->cruise_velocity * motion->cruise_velocity -
						motion->velocity * motion->velocity) / (2.0f * distance) * step;
			}
			else if (distance > motion->deceleration_boundary)
			{
				// Braking uses the distance still to travel. Written this way to match the original's code.
				*(volatile dword *)&distance = *(dword *)&absolute_remaining;
				if (!(fabs(distance) < k_device_motion_epsilon))
					motion->velocity += (0.0f - motion->velocity * motion->velocity / (2.0f * distance)) * step;
			}
			else
				motion->velocity = motion->cruise_velocity;

			// A change of sign includes landing exactly on the target.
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

		motion->position = CLAMP_TO_RANGE(motion->position, 0.0f, 1.0f);
		current = motion->position;
		channel->set_frame_ratio_and_advance(current, state, object_play_animation_event, device_index);
		device->flags |= k_device_moved_flag;
	}
	if (out_position)
		*out_position = current;
	return result;
}

// Reads a field of the device's definition in the tick update. Direct field access changes the stack layout there.
#define DEVICE_FIELD(type, field) (*(type const *)(definition + (long)offsetof(s_device_definition, field)))

// Advances power and position one tick and returns true to keep the device awake.
// The tick that finishes a motion or clears a forced update still counts. The device index must be live.
// Group motion uses power to set position speed and acceleration. It waits out the opening delay
// at position zero. A position script suspends both group updates. A power script advances its
// animation without changing the device's power level.
// @retail 0x106790
bool __stdcall device_advance_tick(long device_index)
{
	s_device *device = DEVICE_GET(device_index);
	byte const *definition = g_tag_instances[device->definition_index & k_tag_index_mask].bytes;
	bool result = false;
	s_animation_state *state = NULL;
	if (device_has_animation_state(device_index))
		state = device_get_animation_state(device);

	// Advance scripted position animation, or step position toward the position group's target.
	device->flags &= ~k_device_can_move_flag;
	if (device->flags & k_device_scripted_position_flag)
	{
		if (!(device->flags & k_device_position_motion_finished_flag))
		{
			real previous = device->position;
			real position;
			bool finished = device_motion_update(device_index, &device->position_motion,
				state, &device->channels[_device_channel_position], previous, &position);
			device->position = position;
			// The device reports this tick's position change per second. The script keeps its own velocity
			// for the next motion.
			device->position_velocity = (position - previous) / device_tick_length();
			if (finished)
				device->flags |= k_device_position_motion_finished_flag;
			else
				device->flags &= ~k_device_position_motion_finished_flag;
			device_mark_moved(device_index);
			result = true;
		}
	}
	else if (device->position_group_index != NONE)
	{
		s_device_group *group = DEVICE_GROUP_GET(device->position_group_index);
		if (group->value == device->position && device->position_velocity == 0.0f &&
			!(device->flags & k_device_force_update_flag))
		{
			device->delay_ticks = 0;
		}
		else
		{
			if (state && device_channel_valid(&device->channels[_device_channel_position]))
				device->channels[_device_channel_position].set_frame_ratio(device->position);

			// Blend powered and depowered position speed and acceleration by current power.
			real acceleration = DEVICE_FIELD(real, position_acceleration) * device->power;
			acceleration += DEVICE_FIELD(real, depowered_position_acceleration) * (1.0f - device->power);
			real speed = DEVICE_FIELD(real, position_speed) * device->power;
			speed += DEVICE_FIELD(real, depowered_position_speed) * (1.0f - device->power);
			bool was_opening = device->position_velocity > 0.0f;
			device->flags = acceleration > 0.0f && speed > 0.0f ?
				device->flags | k_device_can_move_flag : device->flags & ~k_device_can_move_flag;

			// Wait out the opening delay at position zero before starting movement.
			if (!((real)device->delay_ticks * device_tick_length() >= DEVICE_FIELD(real, delay_seconds)) &&
				device->position == 0.0f && !(device->position > group->value))
			{
				++device->delay_ticks;
				if (device->delay_ticks == 1)
					device_play_effect(device_index, DEVICE_FIELD(long, delay_effect.tag_index));
			}
			else
			{
				// Compare velocities before and after the step to detect starts and reversals.
				real previous_velocity = device->position_velocity;
				real previous = device->position;
				if (fabs(previous_velocity) > speed)
					device->position_velocity = was_opening ? speed : 0.0f - speed;
				bool reached = real_approach_with_acceleration(&device->position, &device->position_velocity,
					group->value, device_tick_length(), speed, acceleration,
					(DEVICE_FIELD(byte, flags_low) & k_device_definition_position_wraps_flag) != 0, 0.0f, 1.0f);

				// Even at a partial or wrapped target, positive incoming velocity selects opened, otherwise closed.
				// A forced update from rest can select closed without moving. Either entry can be a sound or empty.
				if (reached)
					device_play_effect(device_index, was_opening ?
						DEVICE_FIELD(long, opened_effect.tag_index) : DEVICE_FIELD(long, closed_effect.tag_index));
				else if (device->position_velocity != 0.0f && device->position_velocity * previous_velocity <= 0.0f)
					device_play_effect(device_index, device->position_velocity > previous_velocity ?
						DEVICE_FIELD(long, opening_effect.tag_index) : DEVICE_FIELD(long, closing_effect.tag_index));

				// Dispatch allowed animation events on the crossed frames.
				// Some sounds play in only one direction.
				if (previous != device->position || (device->flags & k_device_force_update_flag))
				{
					device_mark_moved(device_index);
					if (state && device_channel_valid(&device->channels[_device_channel_position]))
						device->channels[_device_channel_position].set_frame_ratio_and_advance(device->position, state,
							object_play_animation_event, device_index);
				}
			}
			result = true;
		}
	}

	// Advance scripted power animation, or step power toward the power group's target.
	if (device->flags & k_device_scripted_power_flag)
	{
		if (!(device->flags & k_device_power_motion_finished_flag))
		{
			bool finished = device_motion_update(device_index, &device->power_motion,
				state, &device->channels[_device_channel_power], 0.0f, NULL);
			if (finished)
				device->flags |= k_device_power_motion_finished_flag;
			else
				device->flags &= ~k_device_power_motion_finished_flag;
			device_mark_moved(device_index);
			result = true;
		}
	}
	else if (!(device->flags & k_device_scripted_position_flag) && device->power_group_index != NONE)
	{
		s_device_group *group = DEVICE_GROUP_GET(device->power_group_index);
		bool moving = group->value != device->power || device->power_velocity != 0.0f;
		if (moving)
		{
			if (state && animation_channel_has_animation(&device->channels[_device_channel_power]))
				device->channels[_device_channel_power].set_frame_ratio(device->power);
			real previous = device->power;
			real_approach_with_acceleration(&device->power, &device->power_velocity, group->value, device_tick_length(),
				DEVICE_FIELD(real, power_speed), DEVICE_FIELD(real, power_acceleration), false, 0.0f, 1.0f);
			if (previous != device->power)
			{
				device_mark_moved(device_index);
				if (state && animation_channel_has_animation(&device->channels[_device_channel_power]))
					device->channels[_device_channel_power].set_frame_ratio_and_advance(device->power, state,
						object_play_animation_event, device_index);
			}
			result = true;
		}
	}

	// With a position script or group, forced updates continue through the end of the awake countdown.
	// Machines snap each keyframed body (one driven by animation) to the node of its first
	// model body or to the root if that node is NONE. They skip bodies with no model body.
	if (((device->flags & k_device_scripted_position_flag) || device->position_group_index != NONE) &&
		(device->flags & k_device_force_update_flag))
	{
		if ((1 << ((s_object_header_datum *)g_object_headers->data)[device_index & k_object_pool_index_mask].type) & k_object_machine_flag)
		{
			object_refresh_nodes_and_bounds(device_index);
			machine_keyframe_rigid_bodies(device_index, true);
		}
		// The original tests NONE here, after the device lookup.
		if (device_index == NONE || OBJECT_DATUM_AT(device_index)->awake_ticks <= 0)
			device->flags &= ~k_device_force_update_flag;
		return true;
	}
	return result;
}

#undef DEVICE_FIELD

enum
{
	k_device_group_capacity = 0x400,
	k_device_group_alignment_bits = 0  // Requests byte alignment for the records.
};

// Allocates the device group pool and leaves it marked as uninitialized.
// @retail 0x106460
void device_groups_initialize()
{
	g_device_groups.groups = data_new("device groups", k_device_group_capacity,
		sizeof(s_device_group), k_device_group_alignment_bits, g_game_state_allocator);
	g_device_groups.initialized = false;
}

// Releases the device group pool if it is initialized and clears the initialization flag.
// No code sets that flag to true, so the release never runs.
// @retail 0x106490
void device_groups_dispose()
{
	if (g_device_groups.initialized)
	{
		if (g_device_groups.groups)
		{
			data_dispose(g_device_groups.groups);
			g_device_groups.groups = NULL;
		}
		g_device_groups.initialized = false;
	}
}
