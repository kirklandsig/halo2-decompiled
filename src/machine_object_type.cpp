// @flags /O2 /Ob1 /arch:SSE /Gr
/* Machine callbacks turn device power and position into motion for doors and gears.
   They keep rigid bodies in step with animated nodes and update the portals that
   control visibility and sound through doors. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "object_markers.h"
#include "object_queries.h"
#include "animation_playback_sampling.h"
#include "havok_components.h"
#include <math.h>

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif

/* The device fields end at offset 0x1cc, where the machine's own flags begin.
   The position fields hold the device's power. The power fields hold its position,
   from 0 for a closed door to 1 for a fully open door. */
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
	long position_group_index;
	real position;
	real position_velocity;
	long power_group_index;
	real power;
	real power_velocity;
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

/* The door checks both the object and unit flags to decide which units can open it. */
struct s_machine_unit_definition_view
{
	byte unknown000[0xbc];
	dword object_flags;
	byte unknown0c0[0x1ec - 0xc0];
	dword unit_flags;
};

/* A scenario placement can name a separate pathfinding portal for each structure BSP. */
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

void object_refresh_cluster_record(long object_index);
long pathfinding_get_current_block(void);
struct s_pair_table;
bool path_bind_object_nodes(s_pair_table *table, long object_index);
void __stdcall havok_component_apply_phantom_forces(s_havok_component *component, real position);
void simulation_entity_mark_changed(long index, dword mask);
void __stdcall device_mark_moved(long object_index);
bool __stdcall device_group_request_value(long group_index, real value);
short __stdcall objects_search_by_radius(long a, dword type_mask, void const *location, point3f const *position, real radius,
	long *objects, short maximum_count);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
void __stdcall object_refresh_nodes_and_bounds(long object_index);
void object_request_late_update(long object_index);
bool object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index);
void havok_component_rigid_body_linear_velocity_set(long rigid_body_index, s_havok_component *component,
	vector3f const *velocity);
void havok_component_rigid_body_angular_velocity_set(long rigid_body_index, s_havok_component *component,
	vector3f const *velocity);
void havok_component_rigid_body_matrix_set(long rigid_body_index, s_havok_component *component,
	transform4x3f const *matrix);
void havok_component_keyframe_body(long rigid_body_index, s_havok_component *component, transform4x3f const *matrix);
void __stdcall object_play_animation_event(long user, real frame, s_animation_frame_event const *event);
extern vector3f *g_real_math_zero_vector3d;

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

PRIVATE void machine_keyframe_rigid_bodies(long machine_index, bool keyframed);
PRIVATE void machine_release_rigid_bodies(long machine_index);

// Translate the scenario flags to machine flags. Pathfinding policy 1 also looks up the
// current structure's portal and binds the machine to its pathfinding nodes when required.
// @retail 0x115020
void __stdcall machine_place(long machine_index, s_scenario_machine_placement *scenario_machine)
{
	s_machine *machine = MACHINE_GET(machine_index);

	if (scenario_machine->flags & 1)
		machine->flags |= 1;
	if (scenario_machine->flags & 0x20)
		machine->flags |= 2;
	if (scenario_machine->flags & 2)
		machine->flags |= 4;
	if (scenario_machine->flags & 0x10)
		machine->flags |= 8;
	if (scenario_machine->flags & 4)
		machine->flags |= 0x10;
	if (scenario_machine->flags & 8)
		machine->flags |= 0x20;
	machine->placement_index = NONE;
	flags_set_bit(&machine->object_flags.value, 22, false);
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
				flags_set_bit(&machine->object_flags.value, 22, true);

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
		// Policy 1 falls through to set bit 23 even when it finds no portal.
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
	*object_flags |= 0x800;
}

// Every machine uses dynamic lighting. One tag bit enables both static lighting flags.
// The repeated test matches the original's code.
// @retail 0x115190
bool __stdcall machine_new(long machine_index, void const *data, long unused)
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

	if (TEST_FIELD_BIT((machine->physical_state_flags >> 12) & 1))
	{
		if ((!(0.0001f > (real)fabs(machine->position)) || TEST_FIELD_BIT((machine->physical_state_flags >> 10) & 1)) &&
			machine->havok_component_index != NONE)
		{
			s_havok_component *component = havok_component_get(machine->havok_component_index);
			real minimum = TEST_FIELD_BIT((machine->physical_state_flags >> 10) & 1) ? 1.0f : 0.0f;

			havok_component_apply_phantom_forces(component, machine->position > minimum ? machine->position : minimum);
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
			machine->channels[0].set_frame_ratio(machine->power);
		machine->power_velocity = 0.0f;

		real velocity = (1.0f - machine->position) * definition->depowered_velocity +
			definition->powered_velocity * machine->position;

		if (fabs(velocity) > 0.0001f)
		{
			machine->power += g_game_time_globals->rate * velocity;
			if (machine->power >= 1.0f)
			{
				// Finish the old cycle first so its last animation events still fire.
				machine->power -= 1.0f;
				if (animated)
				{
					machine->channels[0].set_frame_ratio_and_advance(1.0f, state, object_play_animation_event, machine_index);
					machine->channels[0].set_frame_ratio(0.0f);
				}
			}

			s_machine *current = MACHINE_GET(machine_index);

			if (current->replication_target_index != NONE)
				simulation_entity_mark_changed(current->replication_target_index, 0x400);
			device_mark_moved(machine_index);
			if (animated)
				machine->channels[0].set_frame_ratio_and_advance(machine->power, state, object_play_animation_event, machine_index);
			if (machine->power_group_index != NONE)
				MACHINE_DEVICE_GROUP_GET(machine->power_group_index)->value = machine->power;
			changed = true;
		}
	}

	if (!(machine->flags & 1) && definition->type == _machine_door)
	{
		changed = true;
		// Each automatic door checks up to 16 units every fourth tick.
		// Distributed clients leave this check to the host.
		if (!((g_game_time_globals->game_time + machine_index) & 3) && g_current_game_options->mode != 4)
		{
			bool open = false;
			real radius = 0.0001f > definition->automatic_activation_radius ? machine->radius :
				definition->automatic_activation_radius;
			long object_indices[MAXIMUM_OBJECTS_OPENING_MACHINE];
			long object_count = objects_search_by_radius(1, 3, &machine->location, &machine->center, radius, object_indices,
				MAXIMUM_OBJECTS_OPENING_MACHINE);

			for (long i = 0; i < object_count; i++)
			{
				s_machine_header *header = MACHINE_HEADER_GET(object_indices[i]);
				s_machine *unit = header->machine;
				s_machine_unit_definition_view *unit_tag =
					(s_machine_unit_definition_view *)g_tag_instances[unit->definition_index & 0xffff].bytes;
				bool can_open = true;

				// Vehicles need unit bit 20. Object bit 14 excludes any unit.
				if (((1 << header->type) & 2) && !(TEST_FIELD_BIT((unit_tag->unit_flags >> 20) & 1)))
					can_open = false;
				else if (TEST_FIELD_BIT((unit->vitality_flags >> 2) & 1))
					continue;
				if ((TEST_FIELD_BIT((unit_tag->object_flags >> 14) & 1)) || !can_open)
					continue;
				// A closed door can restrict which side triggers it. Bit 2 applies to all
				// units and bit 3 applies to units controlled by players.
				if ((machine->flags & 4) || (machine->flags & 8) && *(long *)((byte *)unit + 0x13c) != NONE)
				{
					if (machine->power == 0.0f)
					{
						s_object_marker marker;
						vector3f direction;

						if (object_find_markers(machine_index, 0x7000686, &marker, 1, false) <= 0)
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
				if (machine->power_group_index != NONE)
					device_group_request_value(machine->power_group_index, 1.0f);
				// The -3 start offsets the three ticks between proximity checks.
				machine->door_open_ticks = MACHINE_DOOR_OPEN_TICKS_DELAY;
			}
		}
	}

	if (definition->type == _machine_door)
	{
		// Despite its name, closed is true when the portals should be open.
		bool closed = false;

		if (machine->power_group_index != NONE)
		{
			closed = (machine->device_flags & 0x100) && MACHINE_DEVICE_GROUP_GET(machine->power_group_index)->value != 0.0f ||
				machine->power != 0.0f;
		}

		// The open bit belongs to the portal. Each reference has its own sound obstruction
		// scale, with the range 0 to 1 stored as 0 to 65535.
		for (long i = machine->first_portal_reference; i < machine->first_portal_reference + machine->portal_reference_count; i++)
		{
			long portal_index = MACHINE_STRUCTURE_BSP->portal_references->portal_indices[(word)i];
			real lower_bound = definition->obstruction_lower_bound;
			real obstruction = (definition->obstruction_upper_bound - lower_bound) * machine->power + lower_bound;

			if (closed)
				MACHINE_PORTAL_BITS[portal_index >> 5] |= 1 << (portal_index & 0x1f);
			else
				MACHINE_PORTAL_BITS[portal_index >> 5] &= ~(1 << (portal_index & 0x1f));
			MACHINE_PORTAL_SCALES[i] = machine_round(PIN(obstruction, 0.0f, 1.0f) * 65535.0f);
		}

		// The close timer runs only while the door is fully open.
		if (machine->power == 1.0f && !(machine->flags & 2) && g_current_game_options->mode != 4)
		{
			if ((real)++machine->door_open_ticks * g_game_time_globals->rate > definition->door_open_seconds &&
				machine->power_group_index != NONE)
			{
				device_group_request_value(machine->power_group_index, 0.0f);
			}
			changed = true;
		}
		else
		{
			machine->door_open_ticks = 0;
		}
	}

	bool moved = TEST_FIELD_BIT((machine->device_flags >> 2) & 1);

	if (moved)
	{
		changed = true;
		object_refresh_nodes_and_bounds(machine_index);
		machine->device_flags &= ~4;
	}
	// A moving parent can carry the machine even when its own position stays fixed.
	for (long parent_index = machine->parent_object_index; !moved && parent_index != NONE; )
	{
		s_machine_header *header = MACHINE_HEADER_GET(parent_index);
		s_machine *parent = header->machine;

		if (header->flags & 4)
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

/* Each keyframed body follows its first node. With keyframed set, the body stops and takes
   the node's transform immediately. Otherwise its velocities carry it there in one tick. */
// @retail 0x115b10
PRIVATE void machine_keyframe_rigid_bodies(long machine_index, bool keyframed)
{
	s_machine *machine = MACHINE_GET(machine_index);
	s_physics_node_matrices matrices;

	if (machine->havok_component_index == NONE || !object_model_bind_transforms(&matrices, machine_index))
		return;

	s_havok_component *component = havok_component_get(machine->havok_component_index);

	for (long i = 0; i < component->rigid_bodies.size; i++)
	{
		if (havok_component_rigid_body_get(i, component)->m_motion->kind_code() == 6 &&
			component->rigid_bodies[i].node_count > 0)
		{
			byte *physics = (byte *)matrices.node_indices;
			short const *node_mapping =
				(short const *)(*(byte **)(physics + 0x3c) + component->rigid_bodies[i].nodes[0] * 0x90);

			if (keyframed)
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
	if (!keyframed)
		machine->flags |= 0x40;
	else
		machine->flags &= ~0x40;
}

/* Bit 6 records that the last update set velocities. Clear them once the machine stops. */
// @retail 0x115c70
PRIVATE void machine_release_rigid_bodies(long machine_index)
{
	s_machine *machine = MACHINE_GET(machine_index);

	if ((machine->flags & 0x40) && machine->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(machine->havok_component_index);

		for (long i = 0; i < component->rigid_bodies.size; i++)
		{
			if (havok_component_rigid_body_get(i, component)->m_motion->kind_code() == 6)
			{
				havok_component_rigid_body_linear_velocity_set(i, component, g_real_math_zero_vector3d);
				havok_component_rigid_body_angular_velocity_set(i, component, g_real_math_zero_vector3d);
			}
		}
		machine->flags &= ~0x40;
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
		s_component_property_view *component = (s_component_property_view *)((byte *)g_havok_components->data + (machine->havok_component_index & 0xffff) * 0xa0);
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

void __stdcall callback_ignore_argument(dword value);
struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
struct s_device_type_definition;
extern s_device_type_definition g_object_type_device;
extern s_machine_type_definition g_object_type_machine;

s_machine_type_definition g_object_type_machine =
{
	"machine",
	'mach',
	0x1e0,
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
struct s_object;
s_object *object_try_get(long object_index, dword mask);
long sound_play_on_node(long object_index, short node, point3f const *position, vector3f const *direction,
    real scale, long tag_index);
void __stdcall biped_on_footstep_event(long object_index, s_animation_frame_event const *event);

// The animation supplies the object index in user. Bit 0 allows sound events on player-controlled
// units. Other events can start an effect or pass a footstep to a biped.
// @retail 0xbf600
void __stdcall object_play_animation_event(long user, real frame, s_animation_frame_event const *event)
{
    if (event->category == 1 && event->tag_index != NONE)
    {
        byte *header = g_object_headers->data + (user & 0xffff) * 12;
        byte *object = *(byte **)(header + 8);
        dword type_mask = 1u << object[0xaa];
        long player = NONE;
        if (type_mask & 3)
        {
            byte *unit = (byte *)object_try_get(user, 3);
            player = NONE;
            if (unit) player = *(long *)(unit + 0x13c);
        }
        if ((event->flags & 1) || player == NONE)
        {
            // An absent or unresolved marker places the sound at the origin of node zero.
            s_object_marker marker;
            if (event->marker_name == NONE || event->marker_name == 0x0600008a
                || !object_find_markers(user, event->marker_name, &marker, 1, false))
            {
                marker.node_index = 0;
                marker.node_matrix.position = *g_real_math_origin3d;
                marker.node_matrix.forward = *g_real_math_forward3d;
            }
            sound_play_on_node(user, marker.node_index, &marker.node_matrix.position, &marker.node_matrix.forward,
                1.0f, event->tag_index);
        }
    }
    else if (event->category == 2 && event->tag_index != NONE)
        effect_start_at_object_position(user, 0, 0.0f, event->tag_index, 0.0f, 0, 0);
    else
    {
        byte *header = g_object_headers->data + (user & 0xffff) * 12;
        if (!header[3]) biped_on_footstep_event(user, event);
    }
}

