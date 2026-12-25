// @flags /O2 /arch:SSE /Gr
/* The memory that says which breakable surfaces are whole, reserved in the game state and reset for each map.
   Before it stand a few small functions of the physics code: list nodes, masses, flags, and the search for
   the rigid body that carries a node of an object's model. */

#include "base_definitions.h"
#include "crc.h"
#include "query_node.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>
#include "breakable_surface_state.h"

struct s_object
{
	long definition_index;
	byte unknown04[0xb0];
	long manager_index;
};

struct s_object_header
{
	byte unknown00[8];
	s_object *object;
};

struct s_object_definition_data
{
	byte unknown00[0x38];
	long model_index;
};

struct s_model_data
{
	byte unknown00[0x24];
	long physics_model_index;
};

/* a rigid body of the physics model; node_index is the node it carries, or NONE */
struct s_surface_rigid_body_view
{
	short node_index;
	byte unknown02[0x8e];
};

struct s_surface_physics_model_view
{
	byte unknown00[0x3c];
	s_surface_rigid_body_view *rigid_bodies;
};

struct s_manager_node
{
	byte unknown00[0x48];
	signed char *record_indices;
	long record_index_count;
	byte unknown50[0x10];
};

/* An element (0xa0 bytes) of g_havok_components, the physics of an object. nodes are its rigid bodies, and
   record_indices the bodies of the physics model that each of them stands for. */
struct s_manager_entry
{
	byte unknown00[0x70];
	s_manager_node *nodes;
	long node_count;
	byte unknown78[0x28];
};

real const k_real_zero = 0.0f;

struct s_mass_definition
{
	byte unknown00[0x2c];
	real inverse_mass;
};

struct s_mass_owner
{
	byte unknown00[0x3c];
	s_mass_definition *definition;
	real get_mass() const;
};

struct s_mass_holder
{
	byte unknown00[0x2c];
	real inverse_mass;
	real get_mass() const;
};

struct s_flag_byte
{
	byte value;
	bool is_set() const;
	s_flag_byte *set(byte new_value);
};

// @retail 0x183d90
s_node *s_node::get_next_event() const
{
	return next;
}

/* A body with zero inverse mass returns zero. */
// @retail 0x183dc0 standard
inline real s_mass_owner::get_mass() const
{
	real inverse_mass = definition->inverse_mass;

	return (inverse_mass != 0.0f) ? 1.0f / inverse_mass : 0.0f;
}

// This object stores its own inverse mass.
// @retail 0x183df0
real s_mass_holder::get_mass() const
{
	real body_inverse_mass = inverse_mass;

	if (body_inverse_mass == k_real_zero)
	{
		return k_real_zero;
	}

	return 1.0f / body_inverse_mass;
}

// @retail 0x183e20
bool s_flag_byte::is_set() const
{
	return value != 0;
}

// @retail 0x183e30
s_flag_byte *s_flag_byte::set(byte new_value)
{
	value = new_value;
	return this;
}

byte *g_breakable_surface_state;

// Reserves the memory for the breakable surfaces in the game state and forgets the simulation groups.
// @retail 0x183e40
void breakable_surface_initialize()
{
	long size = 0x4204;
	byte *base = game_state_globals.base_address + game_state_globals.cpu_allocation_size;

	game_state_globals.cpu_allocation_size += 0x4204;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, 4);
	g_breakable_surface_state = base;
	g_breakable_surface_slot_tables.active_slot_count = 0;
	for (long i = 0; i < 8; i++)
	{
		g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
	}
}

// Lets surfaces break and marks every breakable surface as whole, for a new map.
// @retail 0x183ec0
void breakable_surface_initialize_for_map()
{
	memset(g_breakable_surface_state, 0xff, 0x4201);
}

// Starts with the body of the first valid node. Only a higher node index at or below maximum_node_index
// can replace it, so a first node above the limit always wins. Returns NONE if maximum_node_index is NONE
// or no body has a valid node.
// @retail 0x183c60
long havok_component_find_node_body(
	long object_index,
	long maximum_node_index)
{
	long best_node_index = NONE;
	long best_node = NONE;

	if (maximum_node_index != NONE)
	{
		s_object *object = ((s_object_header *)g_object_headers->data)[object_index & 0xFFFF].object;
		s_object_definition_data *definition = (s_object_definition_data *)g_tag_instances[object->definition_index & 0xFFFF].data;
		s_model_data *model = (s_model_data *)g_tag_instances[definition->model_index & 0xFFFF].data;
		s_surface_physics_model_view *physics_model = (s_surface_physics_model_view *)g_tag_instances[model->physics_model_index & 0xFFFF].data;
		s_manager_entry *entry = &((s_manager_entry *)g_havok_components->data)[object->manager_index & 0xFFFF];

		for (long node_index = 0; node_index < entry->node_count; node_index++)
		{
			s_manager_node *node = &entry->nodes[node_index];

			for (long i = 0; i < node->record_index_count; i++)
			{
				s_surface_rigid_body_view *rigid_body = &physics_model->rigid_bodies[node->record_indices[i]];

				if (rigid_body->node_index != NONE && (best_node_index == NONE || (rigid_body->node_index <= maximum_node_index && rigid_body->node_index > best_node_index)))
				{
					best_node_index = rigid_body->node_index;
					best_node = node_index;
				}
			}
		}
	}

	return best_node;
}
