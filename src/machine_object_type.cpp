// @flags /O2 /Ob1 /arch:SSE /Gr
/* Machine callbacks turn device power and position into motion for doors and gears.
   They keep rigid bodies in step with animated nodes and update the portals that
   control visibility and sound through doors. */

#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "object_markers.h"
#include "object_queries.h"
#include "animation_playback_sampling.h"
#include "havok_components.h"
#include <math.h>

#include "machine_object_type.h"
#include "record_pool.h"
#include "object_transforms.h"
#include "pathfinding_surfaces.h"
#include "vocalization_selection.h"
#include "havok_phantom_forces.h"
#include "simulation_entity_create.h"
#include "devices.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "object_model_transforms.h"
#include "game_engine_defaults.h"
#include "object_base_type.h"
#include "sound_play_requests.h"
#include "biped_footstep_events.h"

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif

enum
{
	k_object_has_pathfinding_bit = 22,
	k_device_position_flag = 0x400,
	_simulation_distributed_client = 4,
	k_object_search_collidable_flag = 1,
	_marker_machine_one_sided = 0x7000686,
	_havok_motion_keyframed = 6,
	_animation_event_sound = 1,
	_animation_event_effect = 2
};

#define k_scenario_machine_not_automatic_flag 1
#define k_scenario_machine_one_sided_flag 2
#define k_scenario_machine_one_sided_for_player_flag 0x10
#define k_scenario_machine_never_closes_flag 0x20

#define k_machine_not_automatic_flag 1
#define k_machine_never_closes_flag 2
#define k_machine_one_sided_flag 4
#define k_machine_one_sided_for_player_flag 8
#define k_machine_keyframed_bodies_flag 0x40

#define k_object_dynamic_lighting_flag 0x800
#define k_physical_state_phantom_minimum_power_bit 10
#define k_physical_state_phantom_or_replacement_bit 12
#define k_machine_door_check_tick_mask 3
#define k_vehicle_opens_automatic_doors_bit 20
#define k_unit_vitality_body_depleted_bit 2
#define k_unit_excludes_automatic_doors_bit 14
#define k_device_power_allows_motion_flag 0x100
#define k_machine_portal_scale_maximum 65535.0f
#define k_device_moved_bit 2
#define k_device_moved_flag 4
#define k_object_header_post_physics_update_flag 4
#define k_animation_event_play_for_player_flag 1

/* Device position runs from 0 for a closed door to 1 for a fully open door. */
struct s_machine
{
	long definition_index;
	union
	{
		dword value;
		struct
		{
			dword unknown0 : 11;
			dword dynamic_lighting : 1;
			dword static_lighting : 1;
			dword static_lighting_sideways : 1;
			dword unknown14 : 8;
			dword unknown22 : 1;
			dword unknown23 : 1;
			dword : 8;
		};
	} object_flags;
	byte unknown008[0xc];
	long parent_object_index;
	byte unknown018[0x28 - 0x18];
	s_location location;
	point3f center;
	real radius;
	byte unknown040[0xb4 - 0x40];
	long havok_component_index;
	byte unknown0b8[0xc0 - 0xb8];
	word physical_state_flags;
	byte unknown0c2[0xd4 - 0xc2];
	long replication_target_index;
	byte unknown0d8[0x10a - 0xd8];
	word vitality_flags;
	byte unknown10c[0x12a - 0x10c];
	short animation_state_offset;
	dword device_flags;
	long power_group_index;
	real power;
	real power_velocity;
	long position_group_index;
	real position;
	real position_velocity;
	byte unknown148[0x18c - 0x148];
	c_animation_channel channels[2];
	dword flags;
	long door_open_ticks;
	short placement_index;
	byte unknown1d6[0x1da - 0x1d6];
	short first_portal_reference;
	short portal_reference_count;
};

struct s_machine_header
{
	byte unknown00[2];
	byte flags;
	byte type;
	byte unknown04[4];
	s_machine *machine;
};

struct s_machine_definition
{
	byte unknown000[0xbc];
	dword object_flags;
	byte unknown0c0[0xc8 - 0xc0];
	real powered_velocity;
	byte unknown0cc[4];
	real depowered_velocity;
	byte unknown0d4[0x118 - 0xd4];
	real automatic_activation_radius;
	short type;
	word flags;
	real door_open_seconds;
	real obstruction_lower_bound;
	real obstruction_upper_bound;
	byte unknown12c[4];
	short pathfinding_policy;
};

/* The door checks unit flags at 0xbc and vehicle flags at 0x1ec to decide which units can open it. */
struct s_machine_unit_definition_view
{
	byte unknown000[0xbc];
	dword object_flags;
	byte unknown0c0[0x1ec - 0xc0];
	dword unit_flags;
};

/* A scenario placement can name a separate pathfinding object for each structure BSP. */
struct s_scenario_machine_placement
{
	byte unknown00[0x3c];
	dword flags;
	long portal_count;
	struct s_portal_entry
	{
		short unknown0;
		short portal_index;
	} *portals;
};

/* A machine owns a range of references. Each reference selects a portal between two clusters. */
struct s_machine_portal
{
	short front_cluster_index;
	short back_cluster_index;
	byte unknown04[0x24 - 4];
};

struct s_machine_portal_references
{
	byte unknown00[0xc];
	short *portal_indices;
};

struct s_machine_structure_bsp_view
{
	byte unknown000[0x60];
	s_machine_portal *portals;
	byte unknown064[0x220 - 0x64];
	s_machine_portal_references *portal_references;
};

/* A body with no mapped bone follows the root transform. */
struct s_physics_node_matrices
{
	byte unknown00[8];
	transform4x3f root_matrix;
	byte unknown3c[0x48 - 0x3c];
	short *node_indices;
	byte unknown4c[4];
	transform4x3f *bone_transforms;
};

#define MACHINE_GET(index) (((s_machine_header *)g_object_headers->data)[(index) & 0xffff].machine)
#define MACHINE_HEADER_GET(index) (&((s_machine_header *)g_object_headers->data)[(index) & 0xffff])
#define MACHINE_DEFINITION_GET(index) ((s_machine_definition *)g_tag_instances[(index) & 0xffff].bytes)
#define MACHINE_STRUCTURE_BSP ((s_machine_structure_bsp_view *)g_loaded_level_section)
#define MACHINE_PORTAL_SCALES (g_object_looping_sound_globals->scales)
#define MACHINE_PORTAL_BITS ((dword *)g_machine_portal_open_bits)

enum
{
	_machine_door = 0,
	_machine_platform,
	_machine_gear,

	MAXIMUM_OBJECTS_OPENING_MACHINE = 16,
	MACHINE_DOOR_OPEN_TICKS_DELAY = -3
};

struct s_device_group_view
{
	short identifier;
	word flags;
	real value;
	real desired_value;
};

#define MACHINE_DEVICE_GROUP_GET(index) (&((s_device_group_view *)g_device_groups.groups->data)[(index) & 0xffff])

/* The floating-point instruction rounds before the low 16 bits become the portal scale. */
__forceinline short machine_round(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return (short)result;
}

static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

PRIVATE void machine_keyframe_rigid_bodies(long machine_index, bool snap_immediately);
PRIVATE void machine_release_rigid_bodies(long machine_index);

// Translate the scenario flags to machine flags. Pathfinding policy 1 also looks up the
// current structure's pathfinding object and binds the machine to its nodes when required.
// @retail 0x115020
void __stdcall machine_place(long machine_index, s_scenario_machine_placement *scenario_machine)
{
	s_machine *machine = MACHINE_GET(machine_index);

	if (scenario_machine->flags & k_scenario_machine_not_automatic_flag)
		machine->flags |= k_machine_not_automatic_flag;
	if (scenario_machine->flags & k_scenario_machine_never_closes_flag)
		machine->flags |= k_machine_never_closes_flag;
	if (scenario_machine->flags & k_scenario_machine_one_sided_flag)
		machine->flags |= k_machine_one_sided_flag;
	if (scenario_machine->flags & k_scenario_machine_one_sided_for_player_flag)
		machine->flags |= k_machine_one_sided_for_player_flag;
	if (scenario_machine->flags & 4)
		machine->flags |= 0x10;
	if (scenario_machine->flags & 8)
		machine->flags |= 0x20;
	machine->placement_index = NONE;
	flags_set_bit(&machine->object_flags.value, k_object_has_pathfinding_bit, false);
	flags_set_bit(&machine->object_flags.value, 23, false);

	short policy = 3;

	if (machine->definition_index != NONE)
	{
		switch (MACHINE_DEFINITION_GET(machine->definition_index)->pathfinding_policy)
		{
		case 0:
			policy = 2;
			break;
		case 1:
			policy = 1;
			break;
		case 2:
			policy = 0;
			break;
		default:
			policy = 3;
			break;
		}
	}

	switch (policy)
	{
	case 1:
		if (g_scenario_loaded_structure >= 0 && g_scenario_loaded_structure < scenario_machine->portal_count)
		{
			s_scenario_machine_placement::s_portal_entry const *portal = &scenario_machine->portals[g_scenario_loaded_structure];

			machine->placement_index = portal->portal_index;
			if (portal->portal_index != NONE)
			{
				flags_set_bit(&machine->object_flags.value, k_object_has_pathfinding_bit, true);

				long table = pathfinding_get_current_block();

				if (table)
				{
					short index = portal->portal_index;

					if (index >= 0 && index < *(long *)(table + 0x30) &&
						(*(byte *)(*(long *)(table + 0x34) + index * 0x1c) & 1))
					{
						path_bind_object_nodes((s_pair_table *)table, machine_index);
					}
				}
			}
		}
		// Policy 1 falls through to set bit 23 even when it finds no pathfinding object.
	case 0:
	case 3:
		flags_set_bit(&machine->object_flags.value, 23, true);
		break;
	default:
		break;
	}
	object_refresh_cluster_record(machine_index);
}

struct s_machine_lighting_flags_view
{
	byte field_0[0x11e];
	word : 2;
	word uses_static_lighting : 1;
	word : 13;
};

PRIVATE inline void machine_set_dynamic_lighting(dword *object_flags)
{
	*object_flags |= k_object_dynamic_lighting_flag;
}

// Every machine uses dynamic lighting. One tag bit enables both static lighting flags.
// The repeated test matches the original's code.
// @retail 0x115190
bool __stdcall machine_new(long machine_index, void const *placement, long unused)
{
	s_machine *machine = MACHINE_GET(machine_index);
	s_machine_definition *definition = MACHINE_DEFINITION_GET(machine->definition_index);

	machine_set_dynamic_lighting((dword *)&machine->object_flags);
	if (TEST_FIELD_BIT(((s_machine_lighting_flags_view *)definition)->uses_static_lighting))
		machine->object_flags.static_lighting = true;
	else
		machine->object_flags.static_lighting = false;
	if (TEST_FIELD_BIT(((s_machine_lighting_flags_view *)definition)->uses_static_lighting))
		machine->object_flags.static_lighting_sideways = true;
	else
		machine->object_flags.static_lighting_sideways = false;
	machine->first_portal_reference = NONE;
	machine->portal_reference_count = 0;
	return true;
}

/* When the machine goes away, its portals open and their sound obstruction drops to zero. */
// @retail 0x115220
void __stdcall machine_open_portals(long machine_index)
{
	s_machine *machine = MACHINE_GET(machine_index);

	if (machine->portal_reference_count > 0)
	{
		long i = machine->first_portal_reference;

		if (i < machine->first_portal_reference + machine->portal_reference_count)
		{
			real scale = 0.0f;

			do
			{
				short portal_index = MACHINE_STRUCTURE_BSP->portal_references->portal_indices[(word)i];

				MACHINE_PORTAL_BITS[portal_index >> 5] |= 1 << (portal_index & 0x1f);
				MACHINE_PORTAL_SCALES[i] = machine_round(scale);
			} while (++i < machine->first_portal_reference + machine->portal_reference_count);
		}
	}
}

/* Advance the machine and move its rigid bodies with it. A true result keeps the machine
   awake, even on ticks when an automatic door skips its proximity check. */
// @retail 0x1152e0
bool __stdcall machine_tick(long machine_index)
{
	s_machine *machine = MACHINE_GET(machine_index);
	s_machine_definition *definition = MACHINE_DEFINITION_GET(machine->definition_index);
	s_animation_state *state = NULL;
	bool animated = false;
	bool changed = false;

	if (TEST_FIELD_BIT((machine->physical_state_flags >> k_physical_state_phantom_or_replacement_bit) & 1))
	{
		if ((!(0.0001f > (real)fabs(machine->power)) || TEST_FIELD_BIT((machine->physical_state_flags >> k_physical_state_phantom_minimum_power_bit) & 1)) &&
			machine->havok_component_index != NONE)
		{
			s_havok_component *component = havok_component_get(machine->havok_component_index);
			real minimum = TEST_FIELD_BIT((machine->physical_state_flags >> k_physical_state_phantom_minimum_power_bit) & 1) ? 1.0f : 0.0f;

			havok_component_apply_phantom_forces(component, machine->power > minimum ? machine->power : minimum);
			changed = true;
		}
	}

	if (MACHINE_GET(machine_index)->animation_state_offset != NONE && machine->channels[0].graph_tag_index != NONE &&
		machine->channels[0].animation_id.index != NONE)
	{
		state = (s_animation_state *)((byte *)machine + machine->animation_state_offset);
		animated = true;
	}

	if (definition->type == _machine_gear)
	{
		// The gear's speed varies with the power supply. Each animation cycle runs from 0 to 1.
		if (animated)
			machine->channels[0].set_frame_ratio(machine->position);
		machine->position_velocity = 0.0f;

		real velocity = (1.0f - machine->power) * definition->depowered_velocity +
			definition->powered_velocity * machine->power;

		if (fabs(velocity) > 0.0001f)
		{
			machine->position += g_game_time_globals->seconds_per_tick * velocity;
			if (machine->position >= 1.0f)
			{
				// Finish the old cycle first so its last animation events still fire.
				machine->position -= 1.0f;
				if (animated)
				{
					machine->channels[0].set_frame_ratio_and_advance(1.0f, state, object_play_animation_event, machine_index);
					machine->channels[0].set_frame_ratio(0.0f);
				}
			}

			s_machine *current = MACHINE_GET(machine_index);

			if (current->replication_target_index != NONE)
				simulation_entity_mark_changed(current->replication_target_index, k_device_position_flag);
			device_mark_moved(machine_index);
			if (animated)
				machine->channels[0].set_frame_ratio_and_advance(machine->position, state, object_play_animation_event, machine_index);
			if (machine->position_group_index != NONE)
				MACHINE_DEVICE_GROUP_GET(machine->position_group_index)->value = machine->position;
			changed = true;
		}
	}

	if (!(machine->flags & k_machine_not_automatic_flag) && definition->type == _machine_door)
	{
		changed = true;
		// Each automatic door checks up to 16 units every fourth tick.
		// Distributed clients leave this check to the host.
		if (!((g_game_time_globals->game_time + machine_index) & k_machine_door_check_tick_mask) && g_current_game->simulation_mode != _simulation_distributed_client)
		{
			bool open = false;
			real radius = 0.0001f > definition->automatic_activation_radius ? machine->radius :
				definition->automatic_activation_radius;
			long object_indices[MAXIMUM_OBJECTS_OPENING_MACHINE];
			long object_count = objects_search_by_radius(k_object_search_collidable_flag, k_object_unit_mask, &machine->location, &machine->center, radius, object_indices,
				MAXIMUM_OBJECTS_OPENING_MACHINE);

			for (long i = 0; i < object_count; i++)
			{
				s_machine_header *header = MACHINE_HEADER_GET(object_indices[i]);
				s_machine *unit = header->machine;
				s_machine_unit_definition_view *unit_tag =
					(s_machine_unit_definition_view *)g_tag_instances[unit->definition_index & 0xffff].bytes;
				bool can_open = true;

				// Vehicles need vehicle flag bit 20. Unit flag bit 14 excludes any unit.
				if (((1 << header->type) & k_object_vehicle_flag) && !(TEST_FIELD_BIT((unit_tag->unit_flags >> k_vehicle_opens_automatic_doors_bit) & 1)))
					can_open = false;
				else if (TEST_FIELD_BIT((unit->vitality_flags >> k_unit_vitality_body_depleted_bit) & 1))
					continue;
				if ((TEST_FIELD_BIT((unit_tag->object_flags >> k_unit_excludes_automatic_doors_bit) & 1)) || !can_open)
					continue;
				// A closed door can restrict which side triggers it for all units or for player-controlled units.
				if ((machine->flags & k_machine_one_sided_flag) || (machine->flags & k_machine_one_sided_for_player_flag) && ((s_unit_record *)unit)->controlling_player != NONE)
				{
					if (machine->position == 0.0f)
					{
						s_object_marker marker;
						vector3f direction;

						if (object_find_markers(machine_index, _marker_machine_one_sided, &marker, 1, false) <= 0)
						{
							marker.matrix.position = machine->center;
							object_get_facing_in_world(machine_index, &marker.matrix.forward, NULL);
						}
						vector3d_from_points3d(&marker.matrix.position, &unit->center, &direction);
						if (direction.j * marker.matrix.forward.j + direction.k * marker.matrix.forward.k +
							direction.i * marker.matrix.forward.i > 0.0f)
						{
							continue;
						}
					}
				}
				open = true;
			}

			if (open)
			{
				if (machine->position_group_index != NONE)
					device_group_request_value(machine->position_group_index, 1.0f);
				// The -3 start offsets the three ticks between proximity checks.
				machine->door_open_ticks = MACHINE_DOOR_OPEN_TICKS_DELAY;
			}
		}
	}

	if (definition->type == _machine_door)
	{
		bool portal_open = false;

		if (machine->position_group_index != NONE)
		{
			portal_open = (machine->device_flags & k_device_power_allows_motion_flag) && MACHINE_DEVICE_GROUP_GET(machine->position_group_index)->value != 0.0f ||
				machine->position != 0.0f;
		}

		// The open bit belongs to the portal. Each reference has its own sound obstruction
		// scale, with the range 0 to 1 stored as 0 to 65535.
		for (long i = machine->first_portal_reference; i < machine->first_portal_reference + machine->portal_reference_count; i++)
		{
			long portal_index = MACHINE_STRUCTURE_BSP->portal_references->portal_indices[(word)i];
			real lower_bound = definition->obstruction_lower_bound;
			real obstruction = (definition->obstruction_upper_bound - lower_bound) * machine->position + lower_bound;

			if (portal_open)
				MACHINE_PORTAL_BITS[portal_index >> 5] |= 1 << (portal_index & 0x1f);
			else
				MACHINE_PORTAL_BITS[portal_index >> 5] &= ~(1 << (portal_index & 0x1f));
			MACHINE_PORTAL_SCALES[i] = machine_round(PIN(obstruction, 0.0f, 1.0f) * k_machine_portal_scale_maximum);
		}

		// The close timer runs only while the door is fully open.
		if (machine->position == 1.0f && !(machine->flags & k_machine_never_closes_flag) && g_current_game->simulation_mode != _simulation_distributed_client)
		{
			if ((real)++machine->door_open_ticks * g_game_time_globals->seconds_per_tick > definition->door_open_seconds &&
				machine->position_group_index != NONE)
			{
				device_group_request_value(machine->position_group_index, 0.0f);
			}
			changed = true;
		}
		else
		{
			machine->door_open_ticks = 0;
		}
	}

	bool moved = TEST_FIELD_BIT((machine->device_flags >> k_device_moved_bit) & 1);

	if (moved)
	{
		changed = true;
		object_refresh_nodes_and_bounds(machine_index);
		machine->device_flags &= ~k_device_moved_flag;
	}
	// A moving parent can carry the machine even when its own position stays fixed.
	for (long parent_index = machine->parent_object_index; !moved && parent_index != NONE; )
	{
		s_machine_header *header = MACHINE_HEADER_GET(parent_index);
		s_machine *parent = header->machine;

		if (header->flags & k_object_header_post_physics_update_flag)
			moved = true;
		parent_index = parent->parent_object_index;
	}
	if (moved)
	{
		machine_keyframe_rigid_bodies(machine_index, false);
		changed = true;
		object_request_late_update(machine_index);
	}
	else
	{
		machine_release_rigid_bodies(machine_index);
	}
	return changed;
}

/* Return true when the machine has portals, so the caller can skip its usual cluster test.
   The caller initializes found to false. A visible cluster on either side sets it to true. */
// @retail 0x115a40
bool __stdcall machine_test_cluster_visibility(long machine_index, dword const *cluster_bits, bool *found)
{
	bool result = false;
	s_machine *machine = MACHINE_GET(machine_index);

	if (machine->portal_reference_count > 0)
	{
		s_machine_structure_bsp_view *bsp = MACHINE_STRUCTURE_BSP;
		long i = machine->first_portal_reference;
		long end = machine->first_portal_reference + machine->portal_reference_count;

		for (; i < end; i++)
		{
			s_machine_portal *portal = &bsp->portals[bsp->portal_references->portal_indices[(word)i]];

			if (cluster_bits[portal->front_cluster_index >> 5] & (1 << (portal->front_cluster_index & 0x1f)) ||
				cluster_bits[portal->back_cluster_index >> 5] & (1 << (portal->back_cluster_index & 0x1f)))
			{
				*found = true;
				break;
			}
		}
		result = true;
	}
	return result;
}

/* Each body snaps to its first node or reaches it by velocity in one tick. */
// @retail 0x115b10
PRIVATE void machine_keyframe_rigid_bodies(long machine_index, bool snap_immediately)
{
	s_machine *machine = MACHINE_GET(machine_index);
	s_physics_node_matrices matrices;

	if (machine->havok_component_index == NONE || !object_model_bind_transforms(&matrices, machine_index))
		return;

	s_havok_component *component = havok_component_get(machine->havok_component_index);

	for (long i = 0; i < component->rigid_bodies.size; i++)
	{
		if (havok_component_rigid_body_get(i, component)->m_motion->kind_code() == _havok_motion_keyframed &&
			component->rigid_bodies[i].node_count > 0)
		{
			byte *physics = (byte *)matrices.node_indices;
			short const *node_mapping =
				(short const *)(*(byte **)(physics + 0x3c) + component->rigid_bodies[i].nodes[0] * 0x90);

			if (snap_immediately)
			{
				havok_component_rigid_body_linear_velocity_set(i, component, g_real_math_zero_vector3d);
				havok_component_rigid_body_angular_velocity_set(i, component, g_real_math_zero_vector3d);
				long node_index = *node_mapping;
				havok_component_rigid_body_matrix_set(i, component,
					node_index == NONE ? &matrices.root_matrix : &matrices.bone_transforms[node_index]);
			}
			else
			{
				long node_index = *node_mapping;
				havok_component_keyframe_body(i, component,
					node_index == NONE ? &matrices.root_matrix : &matrices.bone_transforms[node_index]);
			}
		}
	}
	if (!snap_immediately)
		machine->flags |= k_machine_keyframed_bodies_flag;
	else
		machine->flags &= ~k_machine_keyframed_bodies_flag;
}

/* Clear velocities set by the last keyframed update once the machine stops. */
// @retail 0x115c70
PRIVATE void machine_release_rigid_bodies(long machine_index)
{
	s_machine *machine = MACHINE_GET(machine_index);

	if ((machine->flags & k_machine_keyframed_bodies_flag) && machine->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(machine->havok_component_index);

		for (long i = 0; i < component->rigid_bodies.size; i++)
		{
			if (havok_component_rigid_body_get(i, component)->m_motion->kind_code() == _havok_motion_keyframed)
			{
				havok_component_rigid_body_linear_velocity_set(i, component, g_real_math_zero_vector3d);
				havok_component_rigid_body_angular_velocity_set(i, component, g_real_math_zero_vector3d);
			}
		}
		machine->flags &= ~k_machine_keyframed_bodies_flag;
	}
}

struct s_component_property_view
{
	byte unknown00[4];
	dword flags;
	byte unknown08[0x1a - 8];
	byte value1a;
	byte value1b;
	bool havok_component_query_phantom_activity(long key, bool *positive, real *value) const;
};

// A named machine function can report a phantom flag, speed ratio or activity level.
// The caller passes addresses in value and positive for the number and whether it exceeds zero.
// @retail 0x11bd60
bool __stdcall machine_query_function_value(long object_index, long key, long value, long positive)
{
	s_machine *machine = MACHINE_GET(object_index);
	bool result = false;
	if (machine->havok_component_index != NONE)
	{
		s_component_property_view *component = (s_component_property_view *)((byte *)g_havok_components->data + (machine->havok_component_index & 0xffff) * (long)sizeof(s_havok_component));
		if (component->havok_component_query_phantom_activity(key, (bool *)positive, (real *)value))
			result = true;
	}
	return result;
}

/* The dispatcher visits the base object, device and machine in that order.
   The callback at offset 0x80 does nothing. */
struct s_machine_type_definition
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	long unknown0c;
	void *unknown10[7];
	bool (__stdcall *initialize_machine)(long, void const *, long);
	void (__stdcall *place)(long, s_scenario_machine_placement *);
	void *unknown34[2];
	void (__stdcall *handler3c)(long);
	bool (__stdcall *update)(long);
	void *unknown44;
	bool (__stdcall *handler48)(long, dword const *, bool *);
	bool (__stdcall *handler4c)(long, long, long, long);
	void *unknown50[12];
	void (__stdcall *handler80)(dword);
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

s_machine_type_definition g_object_type_machine =
{
	"machine",
	'mach',
	sizeof(s_machine),
	0xa8,
	0x4800b0,
	{ 0, 0, 0, 0, 0, 0, 0 },
	machine_new,
	machine_place,
	{ 0, 0 },
	machine_open_portals,
	machine_tick,
	0,
	machine_test_cluster_visibility,
	machine_query_function_value,
	{ 0 },
	callback_ignore_argument,
	{ &g_object_type_base, &g_object_type_device, &g_object_type_machine }
};


#include "effects.h"

// Plays a sound, starts an effect or forwards a footstep event for an animated object.
// Sound events skip player-controlled units unless allowed by their flags.
// @retail 0xbf600
void __stdcall object_play_animation_event(long object_index, real frame, s_animation_frame_event const *event)
{
	if (event->category == _animation_event_sound && event->tag_index != NONE)
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & 0xffff);
		s_object_common_datum *object = header->object;
		dword type_mask = 1u << object->object_type;
		long player = NONE;
		if (type_mask & k_object_unit_mask)
		{
			s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
			player = NONE;
			if (unit)
				player = unit->controlling_player;
		}
		if ((event->flags & k_animation_event_play_for_player_flag) || player == NONE)
		{
			// An absent or unresolved marker places the sound at the origin of node zero.
			s_object_marker marker;
			if (event->marker_name == NONE || event->marker_name == _marker_unspecified
				|| !object_find_markers(object_index, event->marker_name, &marker, 1, false))
			{
				marker.node_index = 0;
				marker.node_matrix.position = *g_real_math_origin3d;
				marker.node_matrix.forward = *g_real_math_forward3d;
			}
			sound_play_on_node(object_index, marker.node_index, &marker.node_matrix.position, &marker.node_matrix.forward,
				1.0f, event->tag_index);
		}
	}
	else if (event->category == _animation_event_effect && event->tag_index != NONE)
		effect_start_at_object_position(object_index, NULL, 0.0f, event->tag_index, 0.0f, NULL, NULL);
	else
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & 0xffff);
		if (header->type == _object_kind_biped)
			biped_on_footstep_event(object_index, event);
	}
}
