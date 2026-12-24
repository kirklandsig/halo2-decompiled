// @flags /O2 /Ob1 /Gr /arch:SSE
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
void __stdcall havok_object_rebuild_component(long arg_0, dword arg_1);
void havok_memory_relieve_pressure();
void havok_component_remove_from_world(s_havok_component *arg_0);
void __stdcall object_request_deletion(long arg_0);
void __stdcall object_physics_add_to_world(long arg_0);

bool simulation_object_is_client_copy(long object_index);

/* processes the Havok islands flagged as pending in the world's two island lists */
// @retail 0x278f00
void havok_recover_pending_islands()
{
	long local_0[128];
	long local_1[128];
	if (g_havok_island_recovery_pending && !g_havok_cleanup_in_progress)
	{
		g_havok_cleanup_in_progress = true;
		for (long local_2 = 0; local_2 < 2; local_2++)
		{
			s_havok_island_array *local_3;
			if (local_2 == 0)
				local_3 = (s_havok_island_array *)((byte *)g_physics_simulation_world + 8);
			else
				local_3 = (s_havok_island_array *)((byte *)g_physics_simulation_world + 0x14);
			for (long island_index = 0; island_index < local_3->island_count; island_index++)
			{
				s_havok_pending_island *local_5 = local_3->islands[island_index];
				if (!local_5->needs_recovery)
					continue;
				island_index--;
				do
				{
					local_5->needs_recovery = false;
					long local_7 = 0;
					long local_8 = 0;
					long local_9 = 0;
					do
					{
						local_7 = 0;
						local_8 = 0;
						for (long local_10 = 0; local_10 < local_5->body_count; local_10++)
						{
							hkRigidBody *local_11 = local_5->bodies[local_10];
							if (!local_11->m_fixed)
							{
								long local_12 = havok_component_get(havok_entity_property_get((hkEntity *)local_11, 0x2001))->object_index;
								s_havok_island_object_header *local_13 = &((s_havok_island_object_header *)g_object_headers->data)[local_12 & 0xffff];
								bool local_14 = local_9 > 0 || !(((1 << local_13->object_type) & 1) || ((1 << local_13->object_type) & 0x80));
								bool local_15 = false;
								long local_16;
								for (local_16 = 0; local_16 < local_7; local_16++)
								{
									if (local_0[local_16] == local_12)
									{
										local_15 = true;
										break;
									}
								}
								for (local_16 = 0; local_16 < local_8; local_16++)
								{
									if (local_1[local_16] == local_12)
									{
										local_15 = true;
										break;
									}
								}
								if (!local_15)
								{
									if (local_14)
										local_0[local_7++] = local_12;
									else
										local_1[local_8++] = local_12;
								}
							}
						}
						if (local_7 > 0)
							break;
						local_9++;
					} while (local_9 < 2);
					for (long local_10 = 0; local_10 < local_7; local_10++)
					{
						long local_11 = local_0[local_10];
						s_havok_object *local_12 = havok_object_get(local_11);
						if (simulation_object_is_client_copy(local_11))
						{
							((s_havok_object_recovery_flags *)local_12)->has_fixed_motion = true;
							havok_object_rebuild_component(local_11, 0);
						}
						else
						{
							bool local_13 = TEST_FIELD_BIT(((s_havok_object_recovery_flags *)local_12)->is_physics_active);
							if (local_13)
								havok_memory_relieve_pressure();
							local_12 = havok_object_get(local_11);
							long local_14 = local_12->havok_component_index;
							if (local_14 != NONE)
							{
								s_havok_component *local_15 = havok_component_get(local_14);
								long local_16 = local_15->object_index;
								local_15->~s_havok_component();
								record_pool_release(g_havok_components, local_14);
								s_havok_object *local_17 = havok_object_get(local_16);
								if (*((byte *)local_17 + 0xc0) & 1)
								{
									local_17->havok_flag = false;
									(*g_havok_object_count)--;
								}
								local_12->havok_component_index = NONE;
							}
							local_12 = havok_object_get(local_11);
							if (*((byte *)local_12 + 0xc0) & 1)
							{
								local_12->havok_flag = false;
								(*g_havok_object_count)--;
							}
							if (local_13)
							{
								havok_recover_pending_islands();
								havok_memory_relieve_pressure();
							}
							object_request_deletion(local_11);
						}
					}
					for (long local_10 = 0; local_10 < local_8; local_10++)
					{
						long local_11 = local_1[local_10];
						s_havok_object *local_12 = havok_object_get(local_11);
						if (local_12->havok_component_index != NONE)
							havok_component_remove_from_world(havok_component_get(local_12->havok_component_index));
						((s_havok_object_recovery_flags *)local_12)->is_physics_active = false;
						object_physics_add_to_world(local_11);
					}
				} while (false);
			}
		}
		g_havok_cleanup_in_progress = false;
		g_havok_island_recovery_pending = false;
	}
}
