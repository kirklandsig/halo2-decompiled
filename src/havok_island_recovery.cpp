// @flags /O2 /Ob1 /Gr /arch:SSE
// A change in overflow memory use during collision detection or an island merge marks an island for recovery.
// Cleanup checks both island lists and handles each object only once per island.
#include "havok_components.h"

struct s_havok_pending_island
{
	byte field_0[0x3c];
	hkRigidBody **bodies;
	long body_count;
	byte field_44[0x6a];
	bool needs_recovery;
};

struct s_havok_island_array
{
	s_havok_pending_island **islands;
	long island_count;
	long field_8;
};

struct s_havok_island_object_header
{
	byte field_0[3];
	byte object_type;
	byte field_4[4];
	s_havok_object *field_8;
};

struct s_havok_object_recovery_flags
{
	byte field_0[0xc0];
	word : 5;
	word has_fixed_motion : 1;
	word is_physics_active : 1;
	word : 9;
	byte field_c2[0x12];
	long field_d4;
};

extern hkWorld *g_physics_simulation_world;
extern bool g_havok_island_recovery_pending;
extern bool g_havok_cleanup_in_progress;
void __stdcall havok_object_rebuild_component(long object_index, dword flags);
void havok_memory_relieve_pressure();
void havok_component_remove_from_world(s_havok_component *component);
void __stdcall object_request_deletion(long object_index);
void __stdcall object_physics_add_to_world(long object_index);

bool simulation_object_is_client_copy(long object_index);

// Cleanup fixes the motion of client copies and requests deletion of other selected objects.
// It returns any objects set aside for reinsertion to the physics world.
// @retail 0x278f00
void havok_recover_pending_islands()
{
	long cleanup_objects[128];
	long reinsert_objects[128];
	if (g_havok_island_recovery_pending && !g_havok_cleanup_in_progress)
	{
		g_havok_cleanup_in_progress = true;
		for (long list_index = 0; list_index < 2; list_index++)
		{
			s_havok_island_array *island_list;
			if (list_index == 0)
				island_list = (s_havok_island_array *)((byte *)g_physics_simulation_world + 8);
			else
				island_list = (s_havok_island_array *)((byte *)g_physics_simulation_world + 0x14);
			for (long island_index = 0; island_index < island_list->island_count; island_index++)
			{
				s_havok_pending_island *island = island_list->islands[island_index];
				if (!island->needs_recovery)
					continue;
				// Cleanup can change the island list. Check this slot again on the next iteration.
				island_index--;
				do
				{
					island->needs_recovery = false;
					long cleanup_count = 0;
					long reinsert_count = 0;
					long pass_index = 0;
					// The first pass sets aside bipeds and machines (types 0 and 7) for reinsertion.
					// If no other objects qualify, the second pass includes them in cleanup.
					do
					{
						cleanup_count = 0;
						reinsert_count = 0;
						for (long i = 0; i < island->body_count; i++)
						{
							hkRigidBody *candidate = island->bodies[i];
							if (!candidate->m_fixed)
							{
								// Property 0x2001 links the body to its physics component.
								long object = havok_component_get(havok_entity_property_get((hkEntity *)candidate, 0x2001))->object_index;
								s_havok_island_object_header *object_state = &((s_havok_island_object_header *)g_object_headers->data)[object & 0xffff];
								bool cleanup_selection = pass_index > 0 || !(((1 << object_state->object_type) & 1) || ((1 << object_state->object_type) & 0x80));
								// Several bodies can share an object. Check both lists for duplicates.
								bool existing_entry = false;
								long index;
								for (index = 0; index < cleanup_count; index++)
								{
									if (cleanup_objects[index] == object)
									{
										existing_entry = true;
										break;
									}
								}
								for (index = 0; index < reinsert_count; index++)
								{
									if (reinsert_objects[index] == object)
									{
										existing_entry = true;
										break;
									}
								}
								if (!existing_entry)
								{
									if (cleanup_selection)
										cleanup_objects[cleanup_count++] = object;
									else
										reinsert_objects[reinsert_count++] = object;
								}
							}
						}
						if (cleanup_count > 0)
							break;
						pass_index++;
					} while (pass_index < 2);
					for (long i = 0; i < cleanup_count; i++)
					{
						long candidate = cleanup_objects[i];
						s_havok_object *object = havok_object_get(candidate);
						if (simulation_object_is_client_copy(candidate))
						{
							((s_havok_object_recovery_flags *)object)->has_fixed_motion = true;
							havok_object_rebuild_component(candidate, 0);
						}
						else
						{
							// Here object_state records whether physics was active before teardown.
							bool object_state = TEST_FIELD_BIT(((s_havok_object_recovery_flags *)object)->is_physics_active);
							if (object_state)
								havok_memory_relieve_pressure();
							object = havok_object_get(candidate);
							long cleanup_selection = object->havok_component_index;
							if (cleanup_selection != NONE)
							{
								s_havok_component *existing_entry = havok_component_get(cleanup_selection);
								long index = existing_entry->object_index;
								existing_entry->~s_havok_component();
								record_pool_release(g_havok_components, cleanup_selection);
								s_havok_object *owner = havok_object_get(index);
								if (*((byte *)owner + 0xc0) & 1)
								{
									owner->havok_flag = false;
									(*g_havok_object_count)--;
								}
								object->havok_component_index = NONE;
							}
							object = havok_object_get(candidate);
							if (*((byte *)object + 0xc0) & 1)
							{
								object->havok_flag = false;
								(*g_havok_object_count)--;
							}
							if (object_state)
							{
								// The cleanup flag blocks both calls during recovery.
								havok_recover_pending_islands();
								havok_memory_relieve_pressure();
							}
							object_request_deletion(candidate);
						}
					}
					for (long i = 0; i < reinsert_count; i++)
					{
						long candidate = reinsert_objects[i];
						s_havok_object *object = havok_object_get(candidate);
						if (object->havok_component_index != NONE)
							havok_component_remove_from_world(havok_component_get(object->havok_component_index));
						((s_havok_object_recovery_flags *)object)->is_physics_active = false;
						object_physics_add_to_world(candidate);
					}
				} while (false);
			}
		}
		g_havok_cleanup_in_progress = false;
		g_havok_island_recovery_pending = false;
	}
}
