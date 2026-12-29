// @flags /O2 /Ob1 /Gr /arch:SSE
// Frees physics memory by making objects immovable or requesting their deletion on marked islands.
// On a distributed client, an object linked to a simulation entity is a client copy. A copy selected for cleanup
// stays, but its bodies become fixed. Recovery requests deletion of the other objects it selects.
// Bipeds and machines are set aside if a movable body on the island belongs to another kind of object.
// They leave the physics world and go back in.
// An island groups bodies that the solver processes together. When the main pool runs short,
// physics can borrow extra memory. A change in this overflow memory use
// during collision detection or an island merge marks an island for recovery.
// Cleanup checks both island lists. Each pass lists an object with movable bodies
// at most once on that island, even if several bodies belong to it.
#include "object_kinds.h"
#include "physlib_components.h"
#include "physlib_island_recovery.h"
#include "game_physlib_world.h"
#include "physlib_collision_listeners.h"
#include "physlib_memory_pools.h"
#include "physlib_component_removal.h"
#include "object_deletion.h"
#include "object_transforms.h"
#include "simulation_objects.h"
#include "record_pool.h"
#include "physlib_world.h"
#include "object_datum.h"

enum
{
	k_maximum_island_recovery_objects = 128,

	_island_list_active = 0,
	_island_list_inactive,
	k_island_list_count,

	_recovery_pass_defer_bipeds_and_machines = 0,
	_recovery_pass_include_all,
	k_recovery_pass_count
};

// The low byte view keeps the test and clear of is_counted_in_physlib_object_count byte-sized.
// Testing the word bit field directly widens both operations.
#define k_physlib_object_counted_flag 1

// This view of c_physlib_body_group gives the bodies their rigid body fields and
// reaches the recovery flag beyond the group's entity count.
struct s_physlib_pending_island
{
	byte unknown0[0x3c];
	c_physlib_rigid_body_view **bodies;
	long body_count;
	byte unknown44[0x6a];
	bool needs_overflow_recovery;
};

// These are s_object_attachment_view::has_fixed_motion and s_object_common_datum::physics_active.
// One view lets the branches share a word load. Separate views narrow the fixed-motion update to a byte.
struct s_physlib_object_recovery_flags
{
	byte unknown0[0xc0];
	word : 5;
	word has_fixed_motion : 1;
	word physics_active : 1;
	word : 9;
	byte unknownc2[0x12];
	long replication_entity_index;
};

// Frees physics memory on marked islands by making objects immovable or requesting their deletion.
// Does nothing if no recovery is pending or a cleanup is already running.
// Selected client copies get fixed motion. The other selected objects get a deletion request.
// Objects set aside for reinsertion leave the physics world and go back in.
// @retail 0x278f00
void physlib_recover_pending_islands()
{
	long cleanup_objects[k_maximum_island_recovery_objects];
	long reinsert_objects[k_maximum_island_recovery_objects];
	if (g_physlib_island_recovery_pending && !g_physlib_cleanup_in_progress)
	{
		g_physlib_cleanup_in_progress = true;
		// Check the active and inactive island lists for islands marked during overflow.
		for (long list_index = _island_list_active; list_index < k_island_list_count; list_index++)
		{
			s_physlib_simulation_island_list *island_list;
			if (list_index == _island_list_active)
				island_list = &g_physics_simulation_world->active_islands;
			else
				island_list = &g_physics_simulation_world->inactive_islands;
			for (long island_index = 0; island_index < island_list->size; island_index++)
			{
				s_physlib_pending_island *island = (s_physlib_pending_island *)island_list->data[island_index];
				if (!island->needs_overflow_recovery)
					continue;
				// Cleanup can change the island list. Check this slot again on the next iteration.
				island_index--;
				// The body of this loop runs once.
				do
				{
					island->needs_overflow_recovery = false;
					long cleanup_count = 0;
					long reinsert_count = 0;
					long pass_index = _recovery_pass_defer_bipeds_and_machines;
					// The first pass sets aside bipeds and machines for reinsertion.
					// If no other objects qualify, the second pass includes them in cleanup.
					do
					{
						cleanup_count = 0;
						reinsert_count = 0;
						for (long i = 0; i < island->body_count; i++)
						{
							c_physlib_rigid_body_view *body = island->bodies[i];
							if (!body->m_fixed)
							{
								long object_index = physlib_component_get(
									physlib_entity_property_get((c_physlib_entity_view *)body, PHYSLIB_PROPERTY_COMPONENT_INDEX))->object_index;
								// The pool stores fixed-size headers separately from the objects.
								s_object_header_datum *object_header =
									&((s_object_header_datum *)g_object_headers->data)[object_index & k_record_pool_index_mask];
								bool cleanup_selection = pass_index > _recovery_pass_defer_bipeds_and_machines ||
									!(((1 << object_header->type) & k_object_biped_flag) ||
										((1 << object_header->type) & k_object_machine_flag));

								// Several bodies can share an object. Check both lists for duplicates.
								bool existing_entry = false;
								long entry_index;
								for (entry_index = 0; entry_index < cleanup_count; entry_index++)
								{
									if (cleanup_objects[entry_index] == object_index)
									{
										existing_entry = true;
										break;
									}
								}
								for (entry_index = 0; entry_index < reinsert_count; entry_index++)
								{
									if (reinsert_objects[entry_index] == object_index)
									{
										existing_entry = true;
										break;
									}
								}
								if (!existing_entry)
								{
									// As in the original, both lists grow without checking the 128-entry limit.
									if (cleanup_selection)
										cleanup_objects[cleanup_count++] = object_index;
									else
										reinsert_objects[reinsert_count++] = object_index;
								}
							}
						}
						if (cleanup_count > 0)
							break;
						pass_index++;
					} while (pass_index < k_recovery_pass_count);

					// Rebuild client copies with fixed motion. Detach the other selected objects
					// and request their deletion.
					for (long i = 0; i < cleanup_count; i++)
					{
						long object_index = cleanup_objects[i];
						s_physlib_object *object = physlib_object_get(object_index);
						if (simulation_object_is_client_copy(object_index))
						{
							((s_physlib_object_recovery_flags *)object)->has_fixed_motion = true;
							physlib_object_rebuild_component(object_index, 0);
						}
						else
						{
							bool was_physics_active = TEST_FIELD_BIT(((s_physlib_object_recovery_flags *)object)->physics_active);
							// The cleanup flag makes this call return at once.
							if (was_physics_active)
								physlib_memory_relieve_pressure();
							object = physlib_object_get(object_index);
							long component_index = object->physlib_component_index;
							if (component_index != NONE)
							{
								s_physlib_component *component = physlib_component_get(component_index);
								long owner_object_index = component->object_index;
								component->~s_physlib_component();
								record_pool_release(g_physlib_components, component_index);
								s_physlib_object *owner = physlib_object_get(owner_object_index);
								if (((s_object_common_datum *)owner)->rigid_body_flags_low & k_physlib_object_counted_flag)
								{
									owner->is_counted_in_physlib_object_count = false;
									(*g_physlib_object_count)--;
								}
								object->physlib_component_index = NONE;
							}
							object = physlib_object_get(object_index);
							// Clearing the owner's flag above also clears this bit if the component owner is this object.
							if (((s_object_common_datum *)object)->rigid_body_flags_low & k_physlib_object_counted_flag)
							{
								object->is_counted_in_physlib_object_count = false;
								(*g_physlib_object_count)--;
							}
							if (was_physics_active)
							{
								// The cleanup flag makes both calls return at once too.
								physlib_recover_pending_islands();
								physlib_memory_relieve_pressure();
							}
							object_request_deletion(object_index);
						}
					}

					// Only a successful first pass leaves bipeds or machines to reinsert.
					for (long i = 0; i < reinsert_count; i++)
					{
						long object_index = reinsert_objects[i];
						s_physlib_object *object = physlib_object_get(object_index);
						if (object->physlib_component_index != NONE)
							physlib_component_remove_from_world(physlib_component_get(object->physlib_component_index));
						((s_physlib_object_recovery_flags *)object)->physics_active = false;
						object_physics_add_to_world(object_index);
					}
				} while (false);
			}
		}
		g_physlib_cleanup_in_progress = false;
		g_physlib_island_recovery_pending = false;
	}
}
