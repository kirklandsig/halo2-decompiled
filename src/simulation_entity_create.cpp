// @flags /O2 /Gr /arch:SSE
/* Creates and deletes the simulation entities that keep objects the same on all machines of a distributed
   network game, marks their changes and sends events about them.
   Start with simulation_entity_new for one entity or simulation_entities_new for a chain.
   simulation_object_create_entities in simulation_objects.cpp attaches the identifiers to the objects
   and captures their initial state. Two helpers here wake an object and get its position in the world. */

#include "object_kinds.h"
#include "simulation_types.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include "simulation_view_records.h"
#include "simulation_entity_create.h"
#include "simulation_entity_table.h"
#include "replication_entity_table.h"
#include "simulation_session_tracking.h"
#include "simulation_event_queue.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "player_lifecycle.h"
#include "replication_entity_channel.h"
#include "simulation_objects.h"
#include "simulation_event_dispatch_and_controls.h"

// Creates an entity and returns its identifier, or NONE on failure.
// Only the distributed host creates one. handler_index is the entity type from e_simulation_entity_type.
// It selects the definition that handles the entity. object_index is the group number for breakable
// surfaces and NONE for game engine globals. The two tests of the world's state match the original's code.
// @retail 0xb57d0
long simulation_entity_new(long handler_index, long object_index)
{
	c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
	long state = world->state;
	long result = NONE;
	if (state == _world_distributed_authority || state == _world_distributed_client)
	{
		if (state != _world_synchronous_client && state != _world_distributed_client)
		{
			c_simulation_entity_database *pool = &world->distribution->replicated_entries;
			result = entity_table_new_entity(pool, handler_index);
			if (result != NONE)
				pool->entries[result & k_entity_index_mask].object_index = object_index;
		}
	}
	return result;
}

// Returns true if it creates the whole chain of entities and records each object's index in its entry.
// Each entry in handler_indices gives the entity type for the corresponding object in object_indices.
// Only the distributed host creates the chain. It holds up to four objects whose entities are created
// and deleted together. No object gets an entity unless the whole chain succeeds.
// The caller attaches the returned identifiers to the objects.
// @retail 0xb5830
bool simulation_entities_new(long *identifiers, long count, long const *handler_indices, long const *object_indices)
{
	bool result = false;
	c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
	long state = world->state;
	if (state == _world_distributed_authority || state == _world_distributed_client)
	{
		if (state != _world_synchronous_client && state != _world_distributed_client)
		{
			c_simulation_entity_database *pool = &world->distribution->replicated_entries;
			if (entity_table_new_entities(identifiers, pool, count, handler_indices))
			{
				for (long i = 0; i < count; i++)
					pool->entries[identifiers[i] & k_entity_index_mask].object_index = object_indices[i];
				result = true;
			}
		}
	}
	return result;
}

/* Detaches the entity from its object. For a locally owned entity, requests deletion of the whole
   chain at its head or of a single unchained entity. Later chain members send no request of their own.
   The unused object_index parameter matches the original's code. */
// @retail 0xb5920
void simulation_entity_delete(long identifier, long object_index)
{
	c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
	long state = world->state;
	if (state == _world_distributed_authority || state == _world_distributed_client)
	{
		c_simulation_entity_database *pool = &world->distribution->replicated_entries;
		long index = identifier & k_entity_index_mask;
		s_replication_entity_table *first_table = pool->slot_table;
		s_simulation_entity *slot = &pool->entries[index];
		byte flags = first_table->slots[index].flags;
		slot->has_game_entity = 0;
		slot->object_index = NONE;
		if (flags & _replication_slot_locally_owned_flag)
		{
			s_replication_entity_table *slot_table = pool->slot_table;
			byte current_flags = slot_table->slots[index].flags;
			if (current_flags & _replication_slot_chain_head_flag)
				replication_table_queue_deletion_chain(slot_table, identifier);
			else if (!(current_flags & _replication_slot_chain_member_flag))
				replication_table_queue_deletion(slot_table, identifier);
		}
	}
}

// Marks fields of a locally owned entity for comparison with the game.
// Only the distributed host sets these marks. Each bit in mask selects one field.
// entry_table_flush_updates checks the marked fields before the host sends the frame's packets.
// @retail 0xb58c0
void simulation_entity_mark_changed(long identifier, dword mask)
{
	// Taking the address keeps the identifier on the stack.
	long const *identifier_reference = &identifier;
	c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
	long state = world->state;

	if (state == _world_distributed_authority || state == _world_distributed_client)
	{
		if (state != _world_synchronous_client && state != _world_distributed_client)
		{
			c_simulation_entity_database *pool = &world->distribution->replicated_entries;

			if (pool->slot_table->slots[*identifier_reference & k_entity_index_mask].is_locally_owned)
			{
				s_simulation_entity *entry = &pool->entries[*identifier_reference & k_entity_index_mask];
				entry->dirty_fields = entry->dirty_fields | mask;
			}
		}
	}
}

// Marks an object and every object that it is attached to as awake, so that they are updated. Does nothing
// if the object is awake already.
// @retail 0xb7360
void object_wake_with_parents(long object_index)
{
	s_record_pool *object_pool = g_object_headers;
	s_object_header_datum *headers = (s_object_header_datum *)object_pool->data;
	s_object_header_datum *header = &headers[object_index & k_object_pool_index_mask];

	if (!(header->flags & k_object_header_awake))
	{
		while (object_index != NONE)
		{
			header = &headers[object_index & k_object_pool_index_mask];
			header->is_awake = 1;
			headers = (s_object_header_datum *)object_pool->data;
			object_index = headers[object_index & k_object_pool_index_mask].object->parent_index;
		}
	}
}

// Takes a point from the frame of the parent's node to the world and returns result.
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

// Writes the object's world position to result and returns it. An attached object takes its position
// from the frame of its parent's node.
// @retail 0xb9dd0
point3f *object_get_world_position(long object_index, point3f *result)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_common_datum *object = headers[object_index & k_object_pool_index_mask].object;
	if (object->parent_index == NONE)
	{
		*result = object->position;
		return result;
	}
	s_object_common_datum *parent = headers[object->parent_index & k_object_pool_index_mask].object;
	// The node matrices follow the parent's fixed fields at an offset stored in the parent.
	transform4x3f *matrix = (transform4x3f *)((byte *)parent + parent->node_matrices_offset) + object->attached_node_index;
	return transform_parent_point(matrix, &object->position, result);
}

// Returns the simulation entity type for an object definition or NONE if the object gets no entity.
// A variant child is an object that its parent's model variant attaches to the parent.
// For these children is_root is false. A vehicle becomes a turret and a weapon gets no entity.
// Scenery needs a model with damage regions or joints.
// @retail 0xb5990
long simulation_entity_type_from_definition(long tag_index, bool is_root)
{
	s_object_definition *definition = (s_object_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	long result = NONE;
	switch (definition->object_type)
	{
	case _object_kind_biped:
		result = _simulation_entity_unit;
		break;
	case _object_kind_weapon:
		if (is_root)
			result = _simulation_entity_weapon;
		break;
	case _object_kind_vehicle:
		result = is_root ? _simulation_entity_vehicle : _simulation_entity_turret;
		break;
	case _object_kind_equipment:
		result = _simulation_entity_item;
		break;
	case _object_kind_garbage:
		result = _simulation_entity_item;
		break;
	case _object_kind_projectile:
		result = _simulation_entity_projectile;
		break;
	case _object_kind_machine:
		result = _simulation_entity_device;
		break;
	case _object_kind_control:
		result = _simulation_entity_device;
		break;
	case _object_kind_scenery:
		if (definition->model_tag_index != NONE)
		{
			s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
			if (model->damage_info_count > 0 && (model->damage_info->region_count > 0 || model->damage_info->joint_count > 0))
				goto model_kind;
		}
		break;

	case _object_kind_light_fixture:
		break;
	case _object_kind_sound_scenery:
		break;
	case _object_kind_crate:
model_kind:
		result = _simulation_entity_generic;
		break;
	}
	return result;
}

// Queues an event for the other machines. The host excludes the given player's machine.
// A client sends only to the host. A view represents one remote machine and can receive events
// once its connection is established. If player_index is NONE or the player's machine is not found,
// every established view is eligible.
// object_indices is the address of an array of up to two objects. The host names them by the entities it owns, a
// client by those it received. If the first object has no entity, nothing is sent.
// @retail 0xb5a70
void __stdcall simulation_event_send_excluding_player(long player_index, long type, long count, long object_indices,
	long size, void const *data, long timeout)
{
	long entities[k_event_entity_limit];
	c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
	long state = world->state;
	if (state == _world_distributed_authority || state == _world_distributed_client)
	{
		s_event_distribution *distribution = &world->distribution->events;
		for (long i = 0; i < count; i++)
		{
			if (state != _world_synchronous_client && state != _world_distributed_client)
				entities[i] = simulation_object_get_owned_entity(((long const *)object_indices)[i]);
			else
				entities[i] = simulation_object_get_received_entity(((long const *)object_indices)[i]);
		}
		if (count <= 0 || entities[0] != NONE)
		{
			dword machine_mask = NONE;
			if (state != _world_synchronous_client && state != _world_distributed_client && player_index != NONE)
			{
				s_player_datum *player = PLAYER_DATUM_AT(player_index);
				if (player->machine_index != NONE)
				{
					s_machine_address const *address =
						&((s_players_globals *)g_local_player_assignments)->machine_addresses[player->machine_index];
					long index = simulation_watcher_find_machine(
						((c_simulation_world_state *)g_simulation_shared_game)->owner, address);
					if (index != NONE)
						machine_mask = ~(1 << index);
				}
			}
			simulation_event_send_to_machines(distribution, type, count, count > 0 ? entities : 0, machine_mask, size, data, timeout);
		}
	}
}

// Sends an event about up to two objects from the host to the machine of one player. object_indices is the
// address of an array of object indices. If the host does not own the first entity, nothing is sent.
// @retail 0xb5ba0
void __stdcall simulation_event_send_to_player(long player_index, long type, long count, long object_indices,
	long size, void const *data, long timeout)
{
	long entities[k_event_entity_limit];
	c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
	long state = world->state;
	if (state == _world_distributed_authority || state == _world_distributed_client)
	{
		s_event_distribution *distribution = &world->distribution->events;
		for (long i = 0; i < count; i++)
		{
			if (state != _world_synchronous_client && state != _world_distributed_client)
				entities[i] = simulation_object_get_owned_entity(((long const *)object_indices)[i]);
			else
				entities[i] = simulation_object_get_received_entity(((long const *)object_indices)[i]);
		}
		if (count <= 0 || entities[0] != NONE)
		{
			if (state != _world_synchronous_client && state != _world_distributed_client && player_index != NONE)
			{
				s_player_datum *player = PLAYER_DATUM_AT(player_index);
				if (player->machine_index != NONE)
				{
					s_machine_address const *address =
						&((s_players_globals *)g_local_player_assignments)->machine_addresses[player->machine_index];
					long index = simulation_watcher_find_machine(
						((c_simulation_world_state *)g_simulation_shared_game)->owner, address);
					if (index != NONE)
						simulation_event_send_to_machines(distribution, type, count, count > 0 ? entities : 0,
							1 << index, size, data, timeout);
				}
			}
		}
	}
}
