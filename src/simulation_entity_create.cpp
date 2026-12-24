// @flags /O2 /Gr /arch:SSE
/* Creates and deletes the simulation entities that keep objects the same on all machines of a distributed
   network game, marks their changes and sends events about them. Two helpers for objects are here too:
   waking an object, and getting its position in the world. */

#include "base_definitions.h"
#include "globals.h"
#include "matrix_products.h"
#include "simulation_view_records.h"

/* The simulation world and its entity table, as far as this file uses them. An entry has the state of an
   entity for all machines: 1 in use, 2 marked for deletion, 4 created by this machine, 8 the first of a
   chain, 0x10 a later one of a chain. */
struct s_world_entry
{
	byte flag0 : 1;
	byte flag1 : 1;
	byte is_locally_owned : 1;
	byte : 5;
	byte unknown01[7];
};

struct s_world_state
{
	byte unknown00[0x44];
	s_world_entry entries[1];
};

struct s_world_slot
{
	byte unknown00[0xc];
	dword flags;
	byte unknown10[0x10];
};

struct s_world_pool
{
	byte unknown00[0xc];
	s_world_state *state;
	byte unknown10[4];
	s_world_slot slots[1];
};

struct s_world_data
{
	byte unknown00[0x2098];
	s_world_pool pool;
};

struct s_world
{
	byte unknown00[4];
	s_world_data *data;
	long state;
};

struct c_entry_table;
struct s_handle_peers;
long entity_table_new_entity(c_entry_table *table, long handler_index);
bool entity_table_new_entities(long *identifiers, c_entry_table *table, long count, long const *handler_indices);
void replication_table_update(s_handle_peers *peers, long handle);
void replication_table_update_chain(s_handle_peers *peers, long handle);

// Creates an entity of the given type for an object, if this machine is the host of a distributed game.
// Returns its identifier, or NONE. For a group of breakable surfaces object_index is the number of the
// group, and for the globals of a game engine it is NONE. The world's state is tested twice to match the
// original's code.
// @retail 0xb57d0
long simulation_entity_new(long handler_index, long object_index)
{
	s_world *world = (s_world *)g_simulation_shared_game;
	long state = world->state;
	long result = NONE;
	if (state == 4 || state == 5)
	{
		if (state != 3 && state != 5)
		{
			s_world_pool *pool = &world->data->pool;
			result = entity_table_new_entity((c_entry_table *)pool, handler_index);
			if (result != NONE)
				*(long *)((byte *)&pool->slots[result & 0x3ff] + 8) = object_index;
		}
	}
	return result;
}

// Creates a chain of entities for up to four joined objects, if this machine is the host of a distributed
// game. Creates all of them or none.
// @retail 0xb5830
bool simulation_entities_new(long *identifiers, long count, long const *handler_indices, long const *object_indices)
{
	bool result = false;
	s_world *world = (s_world *)g_simulation_shared_game;
	long state = world->state;
	if (state == 4 || state == 5)
	{
		if (state != 3 && state != 5)
		{
			s_world_pool *pool = &world->data->pool;
			if (entity_table_new_entities(identifiers, (c_entry_table *)pool, count, handler_indices))
			{
				for (long i = 0; i < count; i++)
					*(long *)((byte *)&pool->slots[identifiers[i] & 0x3ff] + 8) = object_indices[i];
				result = true;
			}
		}
	}
	return result;
}

/* Ends an entity and separates it from its object. If this machine created the entity, the other machines
   delete it too, with the whole chain if it is the first of one; for a later one of a chain nothing is
   sent. object_index is the object of the entity. It is not used, and is there to match the original's
   code. */
// @retail 0xb5920
void simulation_entity_delete(long identifier, long object_index)
{
	s_world *world = (s_world *)g_simulation_shared_game;
	long state = world->state;
	if (state == 4 || state == 5)
	{
		s_world_pool *pool = &world->data->pool;
		long index = identifier & 0x3ff;
		s_world_state *saved_state = pool->state;
		s_world_slot *slot = &pool->slots[index];
		byte flags = *(byte *)&saved_state->entries[index];
		*((byte *)slot + 6) = 0;
		*(long *)((byte *)slot + 8) = NONE;
		if (flags & 4)
		{
			s_world_state *peers = pool->state;
			byte current_flags = *(byte *)&peers->entries[index];
			if (current_flags & 8)
				replication_table_update_chain((s_handle_peers *)peers, identifier);
			else if (!(current_flags & 0x10))
				replication_table_update((s_handle_peers *)peers, identifier);
		}
	}
}

struct s_object
{
	byte unknown00[0x14];
	long parent_index;
	char parent_node;
	byte unknown19[0x64 - 0x19];
	point3f position;
	byte unknown70[0x116 - 0x70];
	short nodes_offset;
};

struct s_object_header
{
	short identifier;
	union
	{
		byte flags;
		struct
		{
			byte flag0 : 1;
			byte is_awake : 1;
			byte : 6;
		};
	};
	byte type;
	byte unknown04[4];
	s_object *object;
};

// Marks parts of an entity's state as changed, one bit of the mask for each, so that the host sends them to
// the other machines. index is the identifier of the entity.
// @retail 0xb58c0
void simulation_entity_mark_changed(long index, dword mask)
{
	long const *index_reference = &index;
	s_world *world = (s_world *)g_simulation_shared_game;
	long state = world->state;

	if (state == 4 || state == 5)
	{
		if (state != 3 && state != 5)
		{
			s_world_pool *pool = &world->data->pool;

			if (pool->state->entries[*index_reference & 0x3ff].is_locally_owned)
			{
				s_world_slot *entry = &pool->slots[*index_reference & 0x3ff];
				entry->flags = entry->flags | mask;
			}
		}
	}
}

// Marks an object and every object that it is attached to as awake, so that they are updated. Does nothing
// if the object is awake already.
// @retail 0xb7360
void object_wake_with_parents(long object_index)
{
	s_record_pool *data = g_object_headers;
	s_object_header *headers = (s_object_header *)data->data;
	s_object_header *header = &headers[object_index & 0xffff];

	if (!(header->flags & 2))
	{
		while (object_index != NONE)
		{
			header = &headers[object_index & 0xffff];
			header->is_awake = 1;
			headers = (s_object_header *)data->data;
			object_index = headers[object_index & 0xffff].object->parent_index;
		}
	}
}

PRIVATE __forceinline point3f *transform_parent_point(transform4x3f const *matrix, point3f const *point, point3f *result)
{
    real x = point->x;
    real y = point->y;
    real z = point->z;
    if (matrix->scale != 1.0f)
    {
        x = matrix->scale * x;
        y = matrix->scale * y;
        z = matrix->scale * z;
    }
    result->x = matrix->rotation.up.i * z + matrix->rotation.left.i * y + matrix->rotation.forward.i * x + matrix->position.x;
    result->y = matrix->rotation.up.j * z + matrix->rotation.left.j * y + matrix->rotation.forward.j * x + matrix->position.y;
    result->z = matrix->rotation.up.k * z + matrix->rotation.left.k * y + matrix->rotation.forward.k * x + matrix->position.z;
    return result;
}

// Gets the object's position in the world, through its parent's node when it is attached.
// @retail 0xb9dd0
point3f *object_get_world_position(long object_index, point3f *result)
{
    s_object_header *headers = (s_object_header *)g_object_headers->data;
    s_object *object = headers[object_index & 0xffff].object;
    if (object->parent_index == NONE)
    {
        *result = object->position;
        return result;
    }
    s_object *parent = headers[object->parent_index & 0xffff].object;
    transform4x3f *matrix = (transform4x3f *)((byte *)parent + parent->nodes_offset) + object->parent_node;
    return transform_parent_point(matrix, &object->position, result);
}

struct s_entity_definition_ab
{
    short kind;
    byte unknown02[0x38 - 2];
    long model_index;
};
struct s_entity_model_ab
{
    byte unknown00[0x60];
    long count;
    byte *entries;
};

// Gets the entity type for the definition of an object, or NONE if such objects are not shared over the
// network. flag is false for an object that belongs to another one: a vehicle then is a turret (15, not 12)
// and a weapon has no entity. Scenery (kind 6) only has an entity if its model has damage regions or
// joints.
// @retail 0xb5990
long simulation_entity_type_from_definition(long tag_index, bool flag)
{
    s_entity_definition_ab *definition = (s_entity_definition_ab *)g_tag_instances[tag_index & 0xffff].bytes;
    long result = NONE;
    switch (definition->kind)
    {
    case 0: result = 9; break;
    case 2:
        if (flag) result = 14;
        break;
    case 1: result = flag ? 12 : 15; break;
    case 3: result = 10; break;
    case 4: result = 10; break;
    case 5: result = 13; break;
    case 7: result = 16; break;
    case 8: result = 16; break;
    case 6:
        if (definition->model_index != NONE)
        {
            s_entity_model_ab *model = (s_entity_model_ab *)g_tag_instances[definition->model_index & 0xffff].bytes;
            if (model->count > 0 && (*(long *)(model->entries + 0xbc) > 0 || *(long *)(model->entries + 0xe0) > 0))
                goto model_kind;
        }
        break;

    case 9: break;
    case 10: break;
    case 11:
model_kind:
        result = 11;
        break;
    }
    return result;
}

struct s_event_distribution;
long simulation_object_get_owned_entity(long index);
long simulation_object_get_received_entity(long index);
long simulation_watcher_find_machine(s_simulation_world_owner const *watcher, s_machine_address const *address);
void simulation_event_send_to_machines(s_event_distribution *distribution, long type, long entity_count,
    long const *entities, dword machine_mask, long size, void const *data, long timeout);

// Sends an event about up to two objects to the other machines, except the machine of one player (NONE for
// no exception). object_indices is the address of the objects. If the first object has no entity, nothing
// is sent. Only the host leaves out a player's machine.
// @retail 0xb5a70
void __stdcall simulation_event_send_excluding_player(long player_index, long type, long count, long object_indices,
    long size, void const *data, long timeout)
{
    long entities[2];
    s_world *world = (s_world *)g_simulation_shared_game;
    long state = world->state;
    if (state == 4 || state == 5)
    {
        s_event_distribution *distribution = (s_event_distribution *)((byte *)world->data + 0xa0ac);
        for (long i = 0; i < count; i++)
        {
            if (state != 3 && state != 5)
                entities[i] = simulation_object_get_owned_entity(((long const *)object_indices)[i]);
            else
                entities[i] = simulation_object_get_received_entity(((long const *)object_indices)[i]);
        }
        if (count <= 0 || entities[0] != NONE)
        {
            dword mask = NONE;
            if (state != 3 && state != 5 && player_index != NONE)
            {
                byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
                if (*(short *)(player + 0x1a) != NONE)
                {
                    s_machine_address const *address = (s_machine_address const *)((byte *)g_local_player_assignments + 0x30) + *(short *)(player + 0x1a);
                    long index = simulation_watcher_find_machine(*(s_simulation_world_owner **)g_simulation_shared_game, address);
                    if (index != NONE)
                        mask = ~(1 << index);
                }
            }
            simulation_event_send_to_machines(distribution, type, count, count > 0 ? entities : 0, mask, size, data, timeout);
        }
    }
}

// Sends an event about up to two objects from the host to the machine of one player. object_indices is the
// address of the objects. If the first object has no entity, nothing is sent.
// @retail 0xb5ba0
void __stdcall simulation_event_send_to_player(long player_index, long type, long count, long object_indices,
    long size, void const *data, long timeout)
{
    long entities[2];
    s_world *world = (s_world *)g_simulation_shared_game;
    long state = world->state;
    if (state == 4 || state == 5)
    {
        s_event_distribution *distribution = (s_event_distribution *)((byte *)world->data + 0xa0ac);
        for (long i = 0; i < count; i++)
        {
            if (state != 3 && state != 5)
                entities[i] = simulation_object_get_owned_entity(((long const *)object_indices)[i]);
            else
                entities[i] = simulation_object_get_received_entity(((long const *)object_indices)[i]);
        }
        if (count <= 0 || entities[0] != NONE)
        {
            if (state != 3 && state != 5 && player_index != NONE)
            {
                byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
                if (*(short *)(player + 0x1a) != NONE)
                {
                    s_machine_address const *address = (s_machine_address const *)((byte *)g_local_player_assignments + 0x30) + *(short *)(player + 0x1a);
                    long index = simulation_watcher_find_machine(*(s_simulation_world_owner **)g_simulation_shared_game, address);
                    if (index != NONE)
                        simulation_event_send_to_machines(distribution, type, count, count > 0 ? entities : 0,
                            1 << index, size, data, timeout);
                }
            }
        }
    }
}
