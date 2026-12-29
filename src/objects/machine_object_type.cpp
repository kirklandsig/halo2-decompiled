// @flags /O2 /Ob1 /arch:SSE /Gr
/* Machines are the doors, platforms and gears of a level. Their power and position normally range from 0 to 1.
   A script can set power outside that range.
   Their callbacks turn power and position into motion for doors and gears. They bind pathfinding sectors
   (patches of navigable surface), move rigid bodies and update portals for visibility and sound.
   They also report the activity of phantom shapes, volumes that can push overlapping bodies.
   A portal connects two clusters, the regions the game tests for visibility.
   Start at machine_tick. For the pose of each part see device_adjust_node_orientations in devices.cpp.
   object_play_animation_event handles animation events for objects. */

#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "data_array.h"
#include "bit_vector.h"
#include "layout_checks.h"
#include "object_dispatch.h"
#include "real_math_types.h"
#include "object_markers.h"
#include "object_queries.h"
#include "animation_playback_sampling.h"
#include "physlib_components.h"
#include <math.h>

#include "machine_object_type.h"
#include "object_transforms.h"
#include "pathfinding_surfaces.h"
#include "path_node_bindings.h"
#include "physlib_phantom_forces.h"
#include "simulation_entity_create.h"
#include "devices.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "object_model_transforms.h"
#include "game_engine_defaults.h"
#include "object_base_type.h"
#include "sound_play_requests.h"
#include "biped_footstep_events.h"
#include "animation_graph_lookups.h"
#include "structure_geometry.h"
#include "structure_cluster_portals.h"
#include "effects.h"
#include "vehicle_tag_definition.h"
#include "physics_model_body_assembly.h"
#include "simulation_object_state.h"
#include "object_lifecycle.h"
#include "game_loop.h"
#include "bitstream_vectors.h"
#include "value_limits.h"
#include "machine_pathfinding_policy.h"

enum
{
	/* The code of a machine's tag, and where in the scenario the placed machines and the list of their tags are. */
	_tag_code_machine = 'mach',
	k_machine_scenario_placements_offset = 0xa8,
	k_machine_scenario_palette_offset = 0xb0,

	/* The string handle (string_handles.h) of the marker whose forward direction is the front of a one-sided door. */
	_marker_machine_one_sided = 0x7000686,
};

// Indices into s_machine::channels. A device animates its position and its power separately.
enum
{
	_device_channel_position = 0,
	_device_channel_power,
	k_device_channel_count
};

// s_machine_path_object::flags. Some sectors of the object move with nodes of the machine (path_bind_object_nodes).
#define k_path_object_has_node_bindings_flag 1

// Bits of s_scenario_machine_placement::flags. machine_place turns them into bits of s_machine::flags.
#define k_scenario_machine_not_automatic_flag 1
#define k_scenario_machine_one_sided_flag 2
#define k_scenario_machine_lock_override_flag 4
#define k_scenario_machine_open_on_melee_flag 8
#define k_scenario_machine_one_sided_for_player_flag 0x10
#define k_scenario_machine_disable_automatic_closing_flag 0x20

// Bits of s_machine::flags beyond those in machine_object_type.h.
#define k_machine_open_on_melee 0x20
// Keyframed bodies follow the animation instead of forces. machine_keyframe_rigid_bodies sets this bit after
// each move that is not a snap, since such a move can leave velocities on them.
#define k_machine_clear_keyframed_velocities_flag 0x40

#define k_object_dynamic_lighting_flag 0x800 // The dynamic_lighting bit of s_machine::object_flags.
#define k_machine_door_check_tick_mask 3 // An automatic door looks for units on one tick in four.

// Bits of s_machine::rigid_body_flags. machine_tick says what they stand for.
#define k_rigid_body_phantom_minimum_power_bit 10
#define k_rigid_body_phantom_or_replacement_bit 12

// What decides whether a unit opens an automatic door: a bit in the flags of a vehicle's tag, one in the unit's
// vitality flags, set when its body has no health left, and one in the unit flags of its tag.
#define k_vehicle_opens_automatic_doors_bit 20
#define k_unit_vitality_body_depleted_bit 2
#define k_unit_excludes_automatic_doors_bit 14

/* A machine in the level: the object and device fields that this file reads, then the machine's own from
   flags on. Device position runs from 0 for a closed door to 1 for a fully open door.
   A device group holds a target value for power or position that several devices can share. power_group_index
   and position_group_index name the groups that this machine follows, or NONE. */
struct s_machine
{
	long definition_index;
	union
	{
		dword value;
		struct
		{
			dword : 11;
			dword dynamic_lighting : 1;
			dword static_lighting : 1;
			dword static_lighting_sideways : 1;
			dword : 18;
		};
	} object_flags;
	byte unknown008[0xc];
	long parent_index;
	byte unknown018[0x28 - 0x18];
	s_location location;
	point3f bounds_center;
	real bounds_radius;
	byte unknown040[0xb4 - 0x40];
	long physlib_component_index;
	byte unknown0b8[0xc0 - 0xb8];
	word rigid_body_flags;
	byte unknown0c2[0xd4 - 0xc2];
	long replication_entity_index;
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
	c_animation_channel channels[k_device_channel_count];
	dword flags;
	long door_open_ticks;  /* Counts up while the fully open door's close timer runs. */
	short pathfinding_index;
	byte unknown1d6[0x1da - 0x1d6];
	/* The portals that the machine opens and closes, a range of portal_references->portal_indices in the BSP. */
	short first_portal_reference;
	short portal_reference_count;
};

CHECK_OFFSET(s_machine, flags, 0x1cc);
CHECK_OFFSET(s_machine, pathfinding_index, 0x1d4);
CHECK_OFFSET(s_machine, first_portal_reference, 0x1da);

/* The machine's tag, with the settings that all machines of one kind share. */
struct s_machine_definition
{
	byte unknown000[0xbc];
	dword device_flags;
	byte unknown0c0[0xc8 - 0xc0];
	real position_speed;  /* At full power. For a gear, animation cycles per second. */
	byte unknown0cc[4];
	real depowered_position_speed;
	byte unknown0d4[0x118 - 0xd4];
	real automatic_activation_radius;  /* World units. Near zero, the machine's own bounds count instead. */
	short type;  /* _machine_door, _machine_platform or _machine_gear */
	word : 2;
	word uses_static_lighting : 1;
	word : 13;
	real door_open_seconds;
	/* How much the door muffles sound at positions 0 and 1, with 1 for the most. Other positions blend the two. */
	real obstruction_when_closed;
	real obstruction_when_open;
	byte unknown12c[4];
	short pathfinding_policy;
};

CHECK_OFFSET(s_machine_definition, door_open_seconds, 0x120);

/* The level's settings for one placed machine. It can name a separate pathfinding object for each
   section of the map (BSP). */
struct s_scenario_machine_placement
{
	byte unknown00[0x3c];
	dword flags;
	long bsp_entry_count;
	struct s_pathfinding_entry
	{
		short unknown0;
		short pathfinding_index;
	} *bsp_entries;
};
CHECK_SIZE(s_scenario_machine_placement, 0x48);

// An object with sectors of its own in the pathfinding data. Placement tests only the low byte of its flags.
struct s_machine_path_object
{
	byte flags;
	byte unknown01[0x1c - 1];
};

// The objects of the loaded BSP's pathfinding data. path_bind_object_nodes reads the same data
// as s_path_object_sector_table.
struct s_machine_path_table
{
	byte unknown00[0x30];
	long object_count;
	s_machine_path_object *objects;
};
CHECK_SIZE(s_machine_path_object, 0x1c);
CHECK_OFFSET(s_machine_path_table, objects, 0x34);

#define MACHINE_GET(index) ((s_machine *)OBJECT_DATUM_AT(index))
#define OBJECT_HEADER_GET(index) (&((s_object_header_datum *)g_object_headers->data)[(index) & k_object_pool_index_mask])
#define MACHINE_DEFINITION_GET(index) ((s_machine_definition *)g_tag_instances[(index) & k_tag_index_mask].bytes)
#define MACHINE_PORTAL_OBSTRUCTIONS (g_object_looping_sound_globals->portal_obstructions)
// The mask stores bytes, but the door updates a full word of 32 portal bits at a time.
#define MACHINE_PORTAL_BITS ((dword *)g_machine_portal_open_bits->open_bits)

enum
{
	/* s_machine_definition::type */
	_machine_door = 0,
	_machine_platform,
	_machine_gear,

	k_machine_maximum_nearby_units = 16,
	k_machine_door_open_ticks_start = -3
};

/* Returns the low 16 bits of the rounded sound obstruction. The floating-point instruction
   rounds before the conversion to a short. */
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

// Sets or clears one bit of an object's flags.
static inline void flags_set_bit(dword *flags, long bit, bool enabled)
{
	if (enabled)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

PRIVATE void machine_clear_keyframed_velocities(long machine_index);

// Applies the scenario settings and binds moving pathfinding sectors to the machine.
// The binding lets a sector follow a moving part of the machine.
// @retail 0x115020
void __stdcall machine_place(long machine_index, s_scenario_machine_placement *scenario_machine)
{
	s_machine *machine = MACHINE_GET(machine_index);

	// Only the flag that disables automatic opening keeps its bit position.
	if (scenario_machine->flags & k_scenario_machine_not_automatic_flag)
		machine->flags |= k_machine_not_automatic_flag;
	if (scenario_machine->flags & k_scenario_machine_disable_automatic_closing_flag)
		machine->flags |= k_machine_never_closes_flag;
	if (scenario_machine->flags & k_scenario_machine_one_sided_flag)
		machine->flags |= k_machine_one_sided_flag;
	if (scenario_machine->flags & k_scenario_machine_one_sided_for_player_flag)
		machine->flags |= k_machine_one_sided_for_player_flag;
	if (scenario_machine->flags & k_scenario_machine_lock_override_flag)
		machine->flags |= k_machine_lock_override_flag;
	if (scenario_machine->flags & k_scenario_machine_open_on_melee_flag)
		machine->flags |= k_machine_open_on_melee;

	machine->pathfinding_index = NONE;
	flags_set_bit(&machine->object_flags.value, k_object_has_pathfinding_bit, false);
	flags_set_bit(&machine->object_flags.value, k_object_skip_pathfinding_obstacle_bit, false);

	// Translate the tag policy before deciding which pathfinding flags to set.
	short policy = _machine_pathfinding_default;

	if (machine->definition_index != NONE)
	{
		switch (MACHINE_DEFINITION_GET(machine->definition_index)->pathfinding_policy)
		{
		case _machine_tag_pathfinding_obstacle:
			policy = _machine_pathfinding_obstacle;
			break;
		case _machine_tag_pathfinding_object:
			policy = _machine_pathfinding_object;
			break;
		case _machine_tag_pathfinding_skip_obstacle:
			policy = _machine_pathfinding_skip_obstacle;
			break;
		default:
			policy = _machine_pathfinding_default;
			break;
		}
	}

	// For a machine with its own sectors, look up the entry for the current structure.
	switch (policy)
	{
	case _machine_pathfinding_object:
		if (g_scenario_loaded_structure >= 0 && g_scenario_loaded_structure < scenario_machine->bsp_entry_count)
		{
			s_scenario_machine_placement::s_pathfinding_entry const *entry =
				&scenario_machine->bsp_entries[g_scenario_loaded_structure];

			machine->pathfinding_index = entry->pathfinding_index;
			if (entry->pathfinding_index != NONE)
			{
				flags_set_bit(&machine->object_flags.value, k_object_has_pathfinding_bit, true);

				s_machine_path_table *table = (s_machine_path_table *)pathfinding_get_current_block();

				if (table)
				{
					short pathfinding_index = entry->pathfinding_index;

					if (pathfinding_index >= 0 && pathfinding_index < table->object_count &&
						(table->objects[pathfinding_index].flags & k_path_object_has_node_bindings_flag))
					{
						path_bind_object_nodes((s_path_object_sector_table *)table, machine_index);
					}
				}
			}
		}
		// Fall through even when this structure has no pathfinding object for the machine.
	case _machine_pathfinding_skip_obstacle:
	case _machine_pathfinding_default:
		flags_set_bit(&machine->object_flags.value, k_object_skip_pathfinding_obstacle_bit, true);
		break;
	default:
		break;
	}
	object_refresh_cluster_record(machine_index);
}

// Sets the dynamic_lighting bit of an object's flags.
PRIVATE inline void machine_set_dynamic_lighting(dword *object_flags)
{
	*object_flags |= k_object_dynamic_lighting_flag;
}

// Sets up a new machine's lighting flags, gives it an empty range of portals and always returns true.
// Every machine uses dynamic lighting. One tag bit enables both static lighting flags.
// The repeated test matches the original's code.
// @retail 0x115190
bool __stdcall machine_new(long machine_index, void const *placement, long out_of_memory_address)
{
	s_machine *machine = MACHINE_GET(machine_index);
	s_machine_definition *definition = MACHINE_DEFINITION_GET(machine->definition_index);

	machine_set_dynamic_lighting(&machine->object_flags.value);
	if (TEST_FIELD_BIT(definition->uses_static_lighting))
		machine->object_flags.static_lighting = true;
	else
		machine->object_flags.static_lighting = false;
	if (TEST_FIELD_BIT(definition->uses_static_lighting))
		machine->object_flags.static_lighting_sideways = true;
	else
		machine->object_flags.static_lighting_sideways = false;
	machine->first_portal_reference = NONE;
	machine->portal_reference_count = 0;
	return true;
}

/* Opens the machine's portals and clears the sound obstruction for each portal reference
   when the machine is removed. */
// @retail 0x115220
void __stdcall machine_open_portals(long machine_index)
{
	s_machine *machine = MACHINE_GET(machine_index);

	if (machine->portal_reference_count > 0)
	{
		long i = machine->first_portal_reference;

		if (i < machine->first_portal_reference + machine->portal_reference_count)
		{
			real obstruction = 0.0f;

			do
			{
				short portal_index = g_loaded_level_section->portal_references->portal_indices[(word)i];

				MACHINE_PORTAL_BITS[portal_index >> k_bit_vector_dword_shift] |= 1 << (portal_index & k_bit_vector_dword_mask);
				MACHINE_PORTAL_OBSTRUCTIONS[i] = machine_round(obstruction);
			} while (++i < machine->first_portal_reference + machine->portal_reference_count);
		}
	}
}

/* Runs the machine for one tick and returns true to keep it awake. Applies the forces of its phantoms, turns
   a gear, requests automatic opening for nearby units and closing when the timer expires, updates the
   door's portals and moves the rigid bodies along.
   An automatic door stays awake even on ticks when it skips its proximity check. */
// @retail 0x1152e0
bool __stdcall machine_tick(long machine_index)
{
	s_machine *machine = MACHINE_GET(machine_index);
	s_machine_definition *definition = MACHINE_DEFINITION_GET(machine->definition_index);
	s_animation_state *state = NULL;
	bool animated = false;
	bool keep_awake = false;

	// A phantom is a volume that tracks and can push overlapping objects. Machine power scales the force.
	// The first bit tested also marks replacement bodies, which a component can use while its phantoms are off.
	// The minimum power bit, which a level script can set, gives the whole component full force even without power.
	if (TEST_FIELD_BIT((machine->rigid_body_flags >> k_rigid_body_phantom_or_replacement_bit) & 1))
	{
		// The negated comparison also lets a power value that is not a number pass.
		if ((!(k_real_epsilon > (real)fabs(machine->power)) ||
			TEST_FIELD_BIT((machine->rigid_body_flags >> k_rigid_body_phantom_minimum_power_bit) & 1)) &&
			machine->physlib_component_index != NONE)
		{
			s_physlib_component *component = physlib_component_get(machine->physlib_component_index);
			real minimum_power =
				TEST_FIELD_BIT((machine->rigid_body_flags >> k_rigid_body_phantom_minimum_power_bit) & 1) ?
				1.0f : 0.0f;

			physlib_component_apply_phantom_forces(component, machine->power > minimum_power ? machine->power : minimum_power);
			keep_awake = true;
		}
	}

	// The original reads the offset through a fresh header lookup before using the position channel.
	if (MACHINE_GET(machine_index)->animation_state_offset != NONE &&
		machine->channels[_device_channel_position].graph_tag_index != NONE &&
		machine->channels[_device_channel_position].animation_id.index != NONE)
	{
		state = (s_animation_state *)((byte *)machine + machine->animation_state_offset);
		animated = true;
	}

	// The gear's speed varies with the power supply. Each animation cycle runs from 0 to 1.
	if (definition->type == _machine_gear)
	{
		if (animated)
			machine->channels[_device_channel_position].set_frame_ratio(machine->position);
		machine->position_velocity = 0.0f;

		real velocity = (1.0f - machine->power) * definition->depowered_position_speed +
			definition->position_speed * machine->power;

		if (fabs(velocity) > k_real_epsilon)
		{
			machine->position += g_game_time_globals->seconds_per_tick * velocity;
			if (machine->position >= 1.0f)
			{
				// Finish the old cycle first so its last animation events still fire.
				machine->position -= 1.0f;
				if (animated)
				{
					machine->channels[_device_channel_position].set_frame_ratio_and_advance(
						1.0f, state, object_play_animation_event, machine_index);
					machine->channels[_device_channel_position].set_frame_ratio(0.0f);
				}
			}

			// The original looks up the object again before notifying the simulation.
			s_machine *current = MACHINE_GET(machine_index);

			if (current->replication_entity_index != NONE)
				simulation_entity_mark_changed(current->replication_entity_index, k_device_position_flag);
			device_mark_moved(machine_index);
			if (animated)
				machine->channels[_device_channel_position].set_frame_ratio_and_advance(
					machine->position, state, object_play_animation_event, machine_index);
			if (machine->position_group_index != NONE)
				DEVICE_GROUP_GET(machine->position_group_index)->value = machine->position;
			keep_awake = true;
		}
	}

	// Automatic doors stay awake between proximity checks.
	if (!(machine->flags & k_machine_not_automatic_flag) && definition->type == _machine_door)
	{
		keep_awake = true;
		// The machine index staggers checks of up to 16 units per door across four ticks.
		// Distributed clients leave the check to the host.
		if (!((g_game_time_globals->game_time + machine_index) & k_machine_door_check_tick_mask) &&
			g_current_game->simulation_mode != _simulation_distributed_client)
		{
			bool unit_requests_opening = false;
			real radius = k_real_epsilon > definition->automatic_activation_radius ? machine->bounds_radius :
				definition->automatic_activation_radius;
			long object_indices[k_machine_maximum_nearby_units];
			long object_count = objects_search_by_radius(k_search_collidable_objects_flag, k_object_unit_mask,
				&machine->location, &machine->bounds_center, radius, object_indices, k_machine_maximum_nearby_units);

			for (long i = 0; i < object_count; i++)
			{
				s_object_header_datum *header = OBJECT_HEADER_GET(object_indices[i]);
				s_unit_record *unit = (s_unit_record *)header->object;
				s_unit_definition *unit_tag =
					(s_unit_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
				bool can_open = true;

				// Vehicles must opt in. Both bipeds and vehicles can be excluded by the unit tag.
				if (((1 << header->type) & k_object_vehicle_flag) &&
					!(TEST_FIELD_BIT((((s_vehicle_tag_definition *)unit_tag)->flags >> k_vehicle_opens_automatic_doors_bit) & 1)))
					can_open = false;
				else if (TEST_FIELD_BIT((unit->vitality_flags_word >> k_unit_vitality_body_depleted_bit) & 1))
					continue;
				if ((TEST_FIELD_BIT((unit_tag->unit.flags >> k_unit_excludes_automatic_doors_bit) & 1)) || !can_open)
					continue;

				// A closed one-sided door rejects units centered in front of the marker plane.
				if ((machine->flags & k_machine_one_sided_flag) ||
					(machine->flags & k_machine_one_sided_for_player_flag) && unit->controlling_player != NONE)
				{
					if (machine->position == 0.0f)
					{
						s_object_marker marker;
						vector3f direction;

						if (object_find_markers(machine_index, _marker_machine_one_sided, &marker, 1, false) <= 0)
						{
							marker.matrix.position = machine->bounds_center;
							object_get_facing_in_world(machine_index, &marker.matrix.forward, NULL);
						}
						vector3d_from_points3d(&marker.matrix.position, &unit->bounds_center, &direction);
						if (direction.j * marker.matrix.forward.j + direction.k * marker.matrix.forward.k +
							direction.i * marker.matrix.forward.i > 0.0f)
						{
							continue;
						}
					}
				}
				unit_requests_opening = true;
			}

			if (unit_requests_opening)
			{
				if (machine->position_group_index != NONE)
					device_group_request_value(machine->position_group_index, 1.0f);
				// The next check is four ticks away. The count starts below zero because the close timer
				// below, if it runs, adds one on this tick already.
				machine->door_open_ticks = k_machine_door_open_ticks_start;
			}
		}
	}

	// A position group can open the portals before the door moves. Without one they close.
	if (definition->type == _machine_door)
	{
		bool portal_open = false;

		if (machine->position_group_index != NONE)
		{
			portal_open = (machine->device_flags & k_device_can_move_flag) &&
				DEVICE_GROUP_GET(machine->position_group_index)->value != 0.0f ||
				machine->position != 0.0f;
		}

		// The open bit belongs to the portal. Each reference has its own sound obstruction,
		// with the range 0 to 1 stored as 0 to 65535.
		for (long i = machine->first_portal_reference; i < machine->first_portal_reference + machine->portal_reference_count; i++)
		{
			long portal_index = g_loaded_level_section->portal_references->portal_indices[(word)i];
			real obstruction_when_closed = definition->obstruction_when_closed;
			real obstruction = (definition->obstruction_when_open - obstruction_when_closed) * machine->position +
				obstruction_when_closed;

			if (portal_open)
				MACHINE_PORTAL_BITS[portal_index >> k_bit_vector_dword_shift] |= 1 << (portal_index & k_bit_vector_dword_mask);
			else
				MACHINE_PORTAL_BITS[portal_index >> k_bit_vector_dword_shift] &= ~(1 << (portal_index & k_bit_vector_dword_mask));
			MACHINE_PORTAL_OBSTRUCTIONS[i] = machine_round(PIN(obstruction, 0.0f, 1.0f) * k_portal_obstruction_range);
		}

		// The close timer runs only while fully open, even with automatic opening off.
		if (machine->position == 1.0f && !(machine->flags & k_machine_never_closes_flag) &&
			g_current_game->simulation_mode != _simulation_distributed_client)
		{
			if ((real)++machine->door_open_ticks * g_game_time_globals->seconds_per_tick > definition->door_open_seconds &&
				machine->position_group_index != NONE)
			{
				device_group_request_value(machine->position_group_index, 0.0f);
			}
			keep_awake = true;
		}
		else
		{
			machine->door_open_ticks = 0;
		}
	}

	// If the machine itself moves, rebuild its pose before moving the rigid bodies that follow it.
	bool moved = TEST_FIELD_BIT((machine->device_flags >> k_device_moved_bit) & 1);

	if (moved)
	{
		keep_awake = true;
		object_refresh_nodes_and_bounds(machine_index);
		machine->device_flags &= ~k_device_moved_flag;
	}
	// A moving parent can carry the machine even when its own position stays fixed.
	for (long parent_index = machine->parent_index; !moved && parent_index != NONE; )
	{
		s_object_header_datum *header = OBJECT_HEADER_GET(parent_index);
		s_object_common_datum *parent = header->object;

		if (header->flags & k_object_header_late_update)
			moved = true;
		parent_index = parent->parent_index;
	}

	if (moved)
	{
		machine_keyframe_rigid_bodies(machine_index, false);
		keep_awake = true;
		object_request_late_update(machine_index);
	}
	else
	{
		// Clear the velocities left by the last moving tick.
		machine_clear_keyframed_velocities(machine_index);
	}
	return keep_awake;
}

/* Tests the clusters on either side of the machine's portals against the supplied mask.
   Returns true if the machine has any portals, so the caller skips the usual cluster test.
   The caller initializes visible to false. A cluster in the mask on either side of a portal
   sets it to true, even if the portal is closed. */
// @retail 0x115a40
bool __stdcall machine_test_cluster_visibility(long machine_index, dword const *cluster_bits, bool *visible)
{
	bool result = false;
	s_machine *machine = MACHINE_GET(machine_index);

	if (machine->portal_reference_count > 0)
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;
		long i = machine->first_portal_reference;
		long end = machine->first_portal_reference + machine->portal_reference_count;

		for (; i < end; i++)
		{
			s_structure_portal *portal = &bsp->portals[bsp->portal_references->portal_indices[(word)i]];

			if (cluster_bits[portal->back_cluster_index >> k_bit_vector_dword_shift] &
					(1 << (portal->back_cluster_index & k_bit_vector_dword_mask)) ||
				cluster_bits[portal->front_cluster_index >> k_bit_vector_dword_shift] &
					(1 << (portal->front_cluster_index & k_bit_vector_dword_mask)))
			{
				*visible = true;
				break;
			}
		}
		result = true;
	}
	return result;
}

/* Moves the keyframed bodies that the machine's animation drives.
   Each follows its first model body's node or the root for NONE. With snap_immediately a body takes its new place at
   once and both its velocities are cleared. Otherwise the physics library sets velocities that bring it there in one
   tick and ignores turns below 0.001 radians. */
// @retail 0x115b10
PRIVATE void machine_keyframe_rigid_bodies(long machine_index, bool snap_immediately)
{
	s_machine *machine = MACHINE_GET(machine_index);
	s_physics_node_matrices matrices;

	if (machine->physlib_component_index == NONE || !object_model_bind_transforms(&matrices, machine_index))
		return;

	s_physlib_component *component = physlib_component_get(machine->physlib_component_index);

	for (long i = 0; i < component->rigid_bodies.size; i++)
	{
		if (physlib_component_rigid_body_get(i, component)->m_motion->kind_code() == _physlib_motion_kind_keyframed &&
			component->rigid_bodies[i].model_body_count > 0)
		{
			byte *physics = (byte *)matrices.physics_model_data;
			// The component can combine several model bodies. The first supplies the driving node.
			// This reads rigid_bodies[model_body_indices[0]].node_index from the physics model's
			// s_physics_model_tag. Byte offsets preserve the load order to match the original's code.
			short const *node_index_address = (short const *)(*(byte **)(physics +
				(long)offsetof(s_physics_model_tag, rigid_bodies)) +
				component->rigid_bodies[i].model_body_indices[0] * (long)sizeof(s_physics_rigid_body) +
				(long)offsetof(s_physics_rigid_body, node_index));

			if (snap_immediately)
			{
				physlib_component_rigid_body_linear_velocity_set(i, component, g_real_math_zero_vector3d);
				physlib_component_rigid_body_angular_velocity_set(i, component, g_real_math_zero_vector3d);
				long node_index = *node_index_address;
				physlib_component_rigid_body_matrix_set(i, component,
					node_index == NONE ? &matrices.root_matrix : &matrices.bone_transforms[node_index]);
			}
			else
			{
				long node_index = *node_index_address;
				physlib_component_keyframe_body(i, component,
					node_index == NONE ? &matrices.root_matrix : &matrices.bone_transforms[node_index]);
			}
		}
	}
	if (!snap_immediately)
		machine->flags |= k_machine_clear_keyframed_velocities_flag;
	else
		machine->flags &= ~k_machine_clear_keyframed_velocities_flag;
}

/* Clears both velocities of all keyframed bodies when the machine stops after a nonsnapping update. */
// @retail 0x115c70
PRIVATE void machine_clear_keyframed_velocities(long machine_index)
{
	s_machine *machine = MACHINE_GET(machine_index);

	if ((machine->flags & k_machine_clear_keyframed_velocities_flag) && machine->physlib_component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(machine->physlib_component_index);

		for (long i = 0; i < component->rigid_bodies.size; i++)
		{
			if (physlib_component_rigid_body_get(i, component)->m_motion->kind_code() == _physlib_motion_kind_keyframed)
			{
				physlib_component_rigid_body_linear_velocity_set(i, component, g_real_math_zero_vector3d);
				physlib_component_rigid_body_angular_velocity_set(i, component, g_real_math_zero_vector3d);
			}
		}
		machine->flags &= ~k_machine_clear_keyframed_velocities_flag;
	}
}

// Returns true if key names one of the phantom functions and the machine has a physics component.
// Writes the active flag, speed ratio or activity level as a real from 0 to 1 at value_address and
// whether it exceeds zero at positive_address. Otherwise returns false and leaves both untouched.
// @retail 0x11bd60
bool __stdcall machine_query_function_value(long object_index, long key, long value_address, long positive_address)
{
	s_machine *machine = MACHINE_GET(object_index);
	bool result = false;
	if (machine->physlib_component_index != NONE)
	{
		// The pool strides over whole components. The property view covers only the first fields.
		s_component_property_view *component = (s_component_property_view *)
			((byte *)g_physlib_components->data + (machine->physlib_component_index & k_record_pool_index_mask) *
				(long)sizeof(s_physlib_component));
		if (component->physlib_component_query_phantom_activity(key, (bool *)positive_address, (real *)value_address))
			result = true;
	}
	return result;
}

/* The machine's entry in the list of object types: its callbacks, and where the scenario keeps its placements.
   Callback slots match s_object_type_definition. Dispatch order is base object, device, machine.
   Creation stops on failure and queries stop at the first answer. The last callback does nothing. */
struct s_machine_type_definition
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *callbacks_before_create[7];
	bool (__stdcall *initialize_machine)(long, void const *, long);
	void (__stdcall *place)(long, s_scenario_machine_placement *);
	void *release_groups;
	void *finish_creation;
	void (__stdcall *remove_object)(long);
	bool (__stdcall *update)(long);
	void *late_update;
	bool (__stdcall *test_cluster_visibility)(long, dword const *, bool *);
	bool (__stdcall *query_function_value)(long, long, long, long);
	void *callbacks_after_query_function_value[12];
	void (__stdcall *ignore_argument)(dword);
	void *type_hierarchy[k_object_type_hierarchy_size];
	void *next;
};

CHECK_OFFSET(s_machine_type_definition, initialize_machine, 0x2c);
CHECK_OFFSET(s_machine_type_definition, type_hierarchy, 0x84);
CHECK_SIZE(s_machine_type_definition, 0xc8);

s_machine_type_definition g_object_type_machine =
{
	"machine",
	_tag_code_machine,
	sizeof(s_machine),
	k_machine_scenario_placements_offset,
	k_machine_scenario_palette_offset,
	sizeof(s_scenario_machine_placement),
	{ 0, 0, 0, 0, 0, 0, 0 },
	machine_new,
	machine_place,
	0,
	0,
	machine_open_portals,
	machine_tick,
	0,
	machine_test_cluster_visibility,
	machine_query_function_value,
	{ 0 },
	callback_ignore_argument,
	{ &g_object_type_base, &g_object_type_device, &g_object_type_machine }
};

// Plays a tagged sound or starts a tagged effect on an animated object.
// A player-controlled unit plays the sound only if the event permits it.
// Bipeds send all other events, including untagged sounds and effects, to the footstep handler.
// @retail 0xbf600
void __stdcall object_play_animation_event(long object_index, real frame, s_animation_frame_event const *event)
{
	if (event->category == _animation_event_category_sound && event->tag_index != NONE)
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
		s_object_common_datum *object = header->object;
		dword type_mask = 1u << object->object_type;
		long controlling_player = NONE;
		if (type_mask & k_object_unit_mask)
		{
			s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
			// Retain the second initialization after the lookup for the original compiler.
			controlling_player = NONE;
			if (unit)
				controlling_player = unit->controlling_player;
		}
		if ((event->flags & k_graph_entry_plays_for_player_flag) || controlling_player == NONE)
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
	else if (event->category == _animation_event_category_effect && event->tag_index != NONE)
		effect_start_at_object_position(object_index, NULL, 0.0f, event->tag_index, 0.0f, NULL, NULL);
	else
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
		if (header->type == _object_kind_biped)
			biped_on_footstep_event(object_index, event);
	}
}
