// @flags /O2 /Ob1 /arch:SSE /Gr
/* The game's side of the world of the physics library. A physics component links an object to its rigid bodies and
   joints. This file gives objects their components, rebuilds them, sets velocities, pushes bodies, wakes those near a
   change and evicts objects when the world is too full. It marks the islands of objects that enter or leave the active
   part of the level. It also allocates the simulation's memory and has the filter that decides which shapes touch, the
   test of a proposed position and a report of memory use whose text goes nowhere.
   Bodies on an island wake and sleep together. The game sets keyframed motion. Fixed bodies stay in place.
   Start at physlib_objects_rebuild for object attachment or physlib_enforce_entity_limit for eviction. */

#include "physlib_floating_point.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "physlib_runtime_pool.h"
#include "object_datum.h"
#include "game_state_memory.h"
#include "data_array.h"
#include "globals.h"
#include "physlib_components.h"
#include "physlib_contact_presence.h"
#include "object_iterator.h"
#include "physlib_reference.h"
#include "contact_shape.h"
#include "object_tag_definitions.h"
#include <xtl.h>

#include "physlib_memory_pools.h"
#include "game_physlib_world.h"
#include "physlib_world_body_access.h"
#include "object_attachment.h"
#include "record_pool.h"
#include "physlib_scenery_map_setup.h"
#include "impacts.h"
#include "game_state_module_callbacks.h"
#include "physlib_island_recovery.h"
#include "object_queries.h"
#include "bit_vector.h"
#include "physlib_component_removal.h"
#include "physlib_component_insertion.h"
#include "simulation_objects.h"
#include "object_deletion.h"
#include "object_memory_and_update.h"
#include "physlib_convex_shape_test.h"
#include "physlib_component_node_body.h"
#include "physlib_overflow_usage.h"
#include "physlib_collision_listeners.h"
#include "physlib_fixed_memory.h"
#include "value_limits.h"
#include "layout_checks.h"
#include "object_lifecycle.h"
#include "tag_links.h"
#include "boundary_overlap_listener.h"
#include "physlib_world_object.h"
#include "physlib_transform_shape.h"
#include "physlib_swept_shape.h"
#include "physlib_component_body_creation.h"
#include "contact_rule_filter.h"
#include "physlib_collection_agent.h"
#include "port_differences.h"
#include "physlib_making_room.h"

#include "physlib_world.h"
#include "physlib_simulation_island.h"
#include "physlib_constraint_entities.h"
#include "physlib_shuffle_orders.h"
#include <stdio.h>
#include <stdarg.h>

// Called for each box that a search of the world's bounding boxes reaches. The result is the fraction of the
// sweep still worth searching. A box sweep passes zero for the ray index, which the callback below ignores.
class c_bounds_search_callback
{
public:
	virtual ~c_bounds_search_callback() {}
	virtual real evaluate(void const *sweep_handle, void const *ray_index) = 0;
};

// The callback of physlib_wake_objects_in_bounds. It requests a wake for eligible owners without updating contacts.
class c_world_contact_update : public c_bounds_search_callback
{
public:
	virtual real evaluate(void const *sweep_handle, void const *ray_index);
};

// @retail 0x1c2580 deleting c_world_contact_update

// Requests a wake for the owner and its parents if the rigid body has a component
// and passes the collision filter against the world's fixed body.
// Returns 1 to keep the full search range.
// @retail 0x1c5690
real c_world_contact_update::evaluate(void const *sweep_handle, void const *ray_index)
{
	// The bounds search supplies the sweep handle, the part of the contact record that identifies the box.
	s_contact_body_view const *root = sweep_handle ?
		(s_contact_body_view const *)((byte const *)sweep_handle - (long)offsetof(s_contact_body_view, sweep_box_index)) : NULL;
	// The world's collision filter exposes the body test through its second base.
	// Pointer arithmetic skips a null check on the base cast to match the original's code.
	pair_object_filter *filter = (pair_object_filter *)(
		(byte *)((c_physlib_world *)g_physics_simulation_world)->collision_filter +
		(long)sizeof(c_physlib_group_filter_reference_base));
	s_physlib_collidable_body *fixed_collidable =
		&((c_physlib_world_object *)physlib_world_get_fixed_body(g_physics_simulation_world))->body;
	if (filter->physlib_mask_filter_test_bodies(root, fixed_collidable).m_bool &&
		root->type == _physlib_collidable_kind_rigid_body && root->entity)
	{
		long component_index = physlib_entity_component_index_get(root->entity);
		if (component_index != NONE)
			object_set_physics_at_rest(physlib_component_get(component_index)->object_index, false);
	}
	return 1.0f;
}

// @retail 0x1c24f0 deleting c_contact_presence

// Notes whether a query finds an eligible rigid body outside the excluded component.
// Bodies without a component can count too.
class c_contact_exclusion : public c_contact_callback
{
public:
	__forceinline c_contact_exclusion() : c_contact_callback(false) {}
	virtual void hit(void const *query, s_contact_body_view const *body);
	bool found_other;
	byte unknown09[3];
	long excluded_component;
};

// Records a hit if the root identifies a rigid body with an entity and the hit shape allows contact.
// Surfaces and user data values 0 through 16 bypass the material check.
// Other shapes require the contact exclusion code for none (k_no_contact_exclusion).
// @retail 0x1d4880
void c_contact_presence::hit(void const *query, s_contact_body_view const *body)
{
	s_contact_body_view const *root = body;
	while (root->parent)
		root = root->parent;
	if (root->type == _physlib_collidable_kind_rigid_body && root->entity && !contact_shape_has_contact_exclusion(body))
		found = true;
}

// Records a hit by the rules of c_contact_presence::hit, unless the body belongs to the excluded component.
// This lets a shape test a proposed position without hitting its own component. NONE excludes nothing.
// @retail 0x1c5400
void c_contact_exclusion::hit(void const *query, s_contact_body_view const *body)
{
	s_contact_body_view const *root = body;
	while (root->parent)
		root = root->parent;
	if (root->type == _physlib_collidable_kind_rigid_body && root->entity)
	{
		long component_index = physlib_entity_property_get(root->entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
		if (!contact_shape_has_contact_exclusion(body) && (excluded_component == NONE || excluded_component != component_index))
		{
			found = true;
			found_other = true;
		}
	}
}

// Sets linear and angular velocities, skipping fixed and keyframed bodies. Vehicles use only the main body.
// A null pointer leaves that velocity alone. Rotation lock blocks angular changes.
// Without force, no velocity changes unless at least one body in the component is active.
// Set force to wake sleeping bodies in the world even with two null pointers. The fixed island stays asleep.
// @retail 0x1c4b00
void physlib_object_set_velocity(long object_index, void *linear, void *angular, bool force)
{
	s_physlib_object *object = physlib_object_get(object_index);
	if (object->physlib_component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(object->physlib_component_index);
		if (force || physlib_component_any_rigid_body_active(component))
		{
			if ((1 << ((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].type) & k_object_vehicle_flag)
			{
				long index = physlib_component_main_rigid_body_index_get(component);
				if (index != NONE && !physlib_component_rigid_body_get(index, component)->m_fixed &&
					!component->rigid_body_keyframed(index))
				{
					if (linear)
						physlib_component_rigid_body_linear_velocity_set(index, component, (vector3f *)linear);
					if (angular)
						physlib_component_rigid_body_angular_velocity_set(index, component, (vector3f *)angular);
				}
			}
			else
			{
				for (long index = 0; index < component->rigid_bodies.size; index++)
				{
					c_physlib_rigid_body_view *body = physlib_component_rigid_body_get(index, component);
					if (!body->m_fixed && body->m_motion->kind_code() != _physlib_motion_kind_keyframed)
					{
						if (linear)
							physlib_component_rigid_body_linear_velocity_set(index, component, (vector3f *)linear);
						if (angular)
							physlib_component_rigid_body_angular_velocity_set(index, component, (vector3f *)angular);
					}
				}
			}
			if (force && TEST_FIELD_BIT(component->is_in_world))
				physlib_component_rigid_bodies_activate(component);
		}
	}
}

/* The startup and runtime pools share a page-aligned block of virtual memory. */
void *g_physlib_memory_block;

// Allocates physics storage and initializes the scratch pool before the first level section.
// The scratch pool is an overflow pool in the borrowed buffer of the visibility queries.
// physlib_start_structure_simulation creates the startup and runtime pools in the main block (g_physlib_memory_block)
// when physics starts for a level section.
// @retail 0x1c25a0
void physlib_allocate_simulation_resources(void)
{
	g_physlib_object_count = (long *)game_state_reserve_block("havok", "havok", sizeof(long));
	*g_physlib_object_count = 0;
	physlib_scenery_map_allocate();
	impacts_initialize();
	physlib_components_initialize();
	physlib_memory_allocate_block();
	physlib_scratch_pool_initialize();
}

// Returns the start of the original allocation.
// The word before the aligned block holds the byte offset back to that address.
PRIVATE __forceinline byte *physlib_get_allocation_base(void *block)
{
	byte *aligned = (byte *)block;
	return aligned - ((long *)aligned)[-1];
}

// Releases the simulation's memory block, component storage and impact records.
// The overflow pools give back their borrowed memory before the main allocation is released.
// @retail 0x1c2600
void physlib_release_simulation_resources(void)
{
	byte *block;

	physlib_overflow_pools_dispose();
	block = physlib_get_allocation_base(g_physlib_memory_block);
	if (!VirtualFree(block, 0, MEM_RELEASE))
	{
		GetLastError();
	}
	g_physlib_memory_block = NULL;
	data_dispose(g_physlib_components);
	g_physlib_components = NULL;
	impacts_dispose();
}

enum
{
	k_physlib_cluster_entered_flag = 1,
	k_physlib_cluster_exited_flag = 2
};

// Returns the component whose bodies the cluster walks visit. A separate lookup preserves the original inlining.
inline s_physlib_component *physlib_component_bodies_get(long component_index)
{
	return &((s_physlib_component *)g_physlib_components->data)[component_index & k_record_pool_index_mask];
}

// Returns true if the component limit permits another object of this type.
// Bipeds, vehicles, machines, crates and creatures need a free slot or, with components
// disabled, a shared count below 512. Other types always pass.
// @retail 0x1c3930
bool physlib_object_type_can_have_component(long definition_index)
{
	// The byte lookup matches the original code for the component limit test.
	byte type =
		g_tag_instances[definition_index & k_tag_index_mask].bytes[(long)offsetof(s_object_definition, object_type_low)];
	bool result = true;

	if ((1 << type) & k_object_units_machines_crates_creatures_mask)
	{
		if (!g_physlib_components_enabled)
		{
			result = *g_physlib_object_count < (int)k_physlib_component_maximum_count;
		}
		else
		{
			result = g_physlib_components->actual_count < g_physlib_components->maximum_count;
		}
	}
	return result;
}

// Counts the object once toward the component limit, even before it has a component.
// is_counted_in_physlib_object_count prevents a second count.
// @retail 0x1c3980
void physlib_object_count(long object_index)
{
	s_physlib_object *object = physlib_object_get(object_index);

	if (!TEST_FIELD_BIT(object->is_counted_in_physlib_object_count))
	{
		object->is_counted_in_physlib_object_count = 1;
		(*g_physlib_object_count)++;
	}
}

// A cluster is a part of the level that can become active or inactive. Both walks read and set
// the two change bits as an unsigned word, though the island declares the field as a short.

// Marks the islands of a component's bodies as entered when its inactive object passes the test for active clusters,
// even if the object stays inactive. The mark is k_physlib_cluster_entered_flag (bit 0) with the current tick.
// The first change each tick clears the island's old flags.
// @retail 0x1c4fc0
void physlib_component_mark_islands_cluster_entered(long component_index)
{
	if (component_index != NONE)
	{
		s_physlib_component *component = physlib_component_bodies_get(component_index);
		long i;

		for (i = 0; i < component->rigid_bodies.size; i++)
		{
			s_physlib_component_rigid_body const *body = &component->rigid_bodies[i];
			c_physlib_simulation_island *state = (c_physlib_simulation_island *)body->rigid_body->m_simulation_island;

			if (state)
			{
				if (state->cluster_change_time != g_game_time_globals->game_time)
				{
					*(word *)&state->cluster_change_flags = 0;
				}
				*(word *)&state->cluster_change_flags |= (long)k_physlib_cluster_entered_flag;
				state->cluster_change_time = g_game_time_globals->game_time;
			}
		}
	}
}

// Marks the islands of a component's bodies as exited when its object fails that test and becomes inactive.
// The mark is k_physlib_cluster_exited_flag (bit 1). Both bits can be set in one tick.
// @retail 0x1c5040
void physlib_component_mark_islands_cluster_exited(long component_index)
{
	if (component_index != NONE)
	{
		s_physlib_component *component = physlib_component_bodies_get(component_index);
		long i;

		for (i = 0; i < component->rigid_bodies.size; i++)
		{
			s_physlib_component_rigid_body const *body = &component->rigid_bodies[i];
			c_physlib_simulation_island *state = (c_physlib_simulation_island *)body->rigid_body->m_simulation_island;

			if (state)
			{
				if (state->cluster_change_time != g_game_time_globals->game_time)
				{
					*(word *)&state->cluster_change_flags = 0;
				}
				*(word *)&state->cluster_change_flags |= (long)k_physlib_cluster_exited_flag;
				state->cluster_change_time = g_game_time_globals->game_time;
			}
		}
	}
}

/* NONE means no rebuild tick has been recorded. */
long g_physlib_objects_rebuild_time = NONE;

enum { k_physlib_rebuild_grace_ticks = 3 };

// Returns true on the tick of a full component rebuild and the next three ticks.
// Collision damage skips these ticks.
// @retail 0x1c58a0
bool physlib_is_rebuild_recent(void)
{
	long time = g_physlib_objects_rebuild_time;
	bool result = false;

	if (time != NONE)
	{
		long game_time = g_game_time_globals->game_time;

		long lower = game_time - k_physlib_rebuild_grace_ticks;

		result = (time < lower ? lower : game_time < time ? game_time : time) == time;
	}
	return result;
}

// The start of c_contact_shape_view in contact_shape.h. The marker compares as an unsigned word.
struct s_physlib_shape_view
{
	byte unknown00[8];
	dword user_data;
};

// The start of s_contact_body_view in contact_shape.h: one link of the chain from a child shape up to its body.
struct s_physlib_collision_body
{
	s_physlib_shape_view *shape;
	long shape_key;
	byte *transform;
	s_physlib_collision_body *parent;
};

// Returns the key of the child just below the nearest marked ancestor of the hit,
// or NONE if there is no such ancestor. k_physlib_bsp_shape_marker marks the level shape and its wrapper.
// @retail 0x1c55b0
long physlib_collision_body_shape_key_get(s_physlib_collision_body const *body)
{
	long result = NONE;

	while (body->parent)
	{
		if (body->parent->shape->user_data == k_physlib_bsp_shape_marker)
		{
			break;
		}
		body = body->parent;
	}
	if (body->parent)
	{
		result = body->shape_key;
	}
	return result;
}

enum { k_physlib_statistics_buffer_bytes = 0x104, k_physlib_statistics_text_limit = 0xfe };

// Formats one line of the statistics into a local buffer and discards the text.
// @retail 0x1c4560
void physlib_printf(char const *format, ...)
{
	char buffer[k_physlib_statistics_buffer_bytes];
	va_list arguments;

	va_start(arguments, format);
	_vsnprintf(buffer, k_physlib_statistics_text_limit, format, arguments);
}

// Deletes the object's component if present and removes the object from the count.
// Deleting the component clears its owner's count flag. The separate test also covers
// objects counted while components were disabled.
// @retail 0x1c37f0
void physlib_object_detach(long object_index)
{
	s_physlib_object *object = physlib_object_get(object_index);

	if (object->physlib_component_index != NONE)
	{
		physlib_component_delete(object->physlib_component_index);
		object->physlib_component_index = NONE;
	}
	object = physlib_object_get(object_index);
	if (TEST_FIELD_BIT(object->is_counted_in_physlib_object_count))
	{
		object->is_counted_in_physlib_object_count = 0;
		(*g_physlib_object_count)--;
	}
}

c_physlib_game_world *g_physics_simulation_world;
long g_physlib_world_entity_count;

struct s_physlib_body_observer_list;

// This view of s_object_header_datum points to the object as an s_physics_object.
struct s_physics_object_header
{
	short identifier;
	byte flags;
	byte type;
	short cluster_index;
	short size;
	struct s_physics_object *object;
};

// Bits of s_physics_object::flags. Fixed motion keeps the bodies built for the object in place.
enum
{
	_object_phantom_or_replacement_bit = 12,
	k_physlib_object_fixed_motion_flag = 0x20
};

// This view names the physics bits. Eviction reads the center and forward direction
// through s_object_common_datum because they fall in the gap after first_child_index.
struct s_physics_object
{
	long tag_index;
	byte unknown004[0xc - 0x4];
	long next_sibling_index;
	long first_child_index;
	byte unknown014[0xb4 - 0x14];
	long physlib_component_index;
	byte unknown0b8[0xc0 - 0xb8];
	union
	{
		word flags;
		struct
		{
			word unknownc0_0 : 6;
			word is_physics_active : 1;
			word unknownc0_7 : 1;
			word is_at_rest : 1;
			word unknownc0_9 : 3;
			word has_phantom_or_replacement_bodies : 1;
			word unknownc0_13 : 3;
		};
	};
	byte unknown0c2[0x11a - 0xc2];
	short region_permutations_offset;
};

// This view separates the phantom, build and replacement bits grouped in remaining_flags.
// A phantom is a volume that tracks overlapping objects and can push them.
// A component can use a replacement body when the game turns off its phantoms.
struct s_physlib_component_flags
{
	short identifier;
	byte unknown02[2];
	union
	{
		dword flags;
		struct
		{
			dword unknown0 : 5;
			dword is_in_world : 1;
			dword unknown6 : 5;
			dword uses_physics_model : 1;
			dword unknown12 : 2;
			dword has_phantom_shapes : 1;
			dword unknown15 : 2;
			dword was_active_at_build : 1;
			dword unknown18 : 2;
			dword uses_replacement_bodies : 1;
			dword unknown21 : 11;
		};
	};
	long object_index;
	byte unknown0c[0xa0 - 0xc];
};

/* Each permutation names its physics permutation or NONE if it has no corresponding physics. */
struct s_model_permutation_view
{
	byte unknown0[6];
	char physics_permutation_index;
	byte unknown7;
};

struct s_model_region_view
{
	byte unknown00[0xc];
	s_model_permutation_view *permutations;
};

struct s_model_view
{
	byte unknown00[0x70];
	long region_count;
	s_model_region_view *regions;
};

PRIVATE inline s_physics_object_header *physics_object_header_get(long object_index)
{
	return &((s_physics_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask];
}

PRIVATE inline s_physics_object *physics_object_get(long object_index)
{
	return physics_object_header_get(object_index)->object;
}

PRIVATE inline s_physlib_component_flags *physlib_component_flags_get(long component_index)
{
	return &((s_physlib_component_flags *)g_physlib_components->data)[component_index & k_record_pool_index_mask];
}

// Removes the fixed body that represents the level's collision geometry, called the BSP.
// The BSP contact listener must detach before the level body leaves the world.
// @retail 0x1c29d0
void physlib_bsp_remove_body(void)
{
	((c_physics_body_island_view *)g_physlib_bsp_rigid_body)->entity_observer_detach(
		(c_physlib_entity_observer *)g_physlib_bsp_contact_listener);
	g_physlib_world_entity_count--;
	g_physics_simulation_world->entity_world_remove((c_physlib_entity_view *)g_physlib_bsp_rigid_body);
	physlib_recover_pending_islands();
}

// Counts an eligible object toward the component limit and builds its physics component if components are enabled.
// The caller detaches any old one first. Bipeds, vehicles, machines, crates and creatures are eligible unless they
// wait for deletion. The root (the outermost object in the attachment chain) must be in a cluster.
// If the object's physics is active, the new component enters the world.
// @retail 0x1c35f0
void __stdcall physlib_object_attach(long object_index)
{
	s_physics_object_header *header = physics_object_header_get(object_index);

	if (((1 << header->type) & k_object_units_machines_crates_creatures_mask) && !(header->flags & k_object_header_pending_deletion))
	{
		long root_index = object_get_root(object_index);
		s_physics_object_header *root = physics_object_header_get(root_index);

		word_flag_set(&header->object->flags, _object_phantom_or_replacement_bit, false);
		if (root->cluster_index != NONE)
		{
			s_physics_object *object = header->object;

			if (g_physlib_components_enabled)
			{
				s_physlib_component_flags *component;

				object->physlib_component_index = physlib_component_new(object_index);
				physlib_component_build_for_object(object->physlib_component_index);
				component = physlib_component_flags_get(object->physlib_component_index);
				if (TEST_FIELD_BIT(object->is_physics_active))
				{
					physlib_component_add_to_world((s_physlib_component *)component);
				}
				// Bit 12 marks phantom shapes or replacement bodies.
				// The pragmas keep this call out of line to match the original's code.
#pragma inline_depth(0)
				word_flag_set(&header->object->flags, _object_phantom_or_replacement_bit,
					TEST_FIELD_BIT(component->has_phantom_shapes) || TEST_FIELD_BIT(component->uses_replacement_bodies));
#pragma inline_depth()
			}
			physlib_object_count(object_index);
		}
	}
}

// Tries to attach missing physics components to object_index and its descendants.
// Stops following a child list if it leads back to starting_parent_index.
// @retail 0x1c36f0
void __stdcall physlib_object_attach_recursive(long starting_parent_index, long object_index)
{
	s_physics_object *object = physics_object_get(object_index);
	long child_index = object->first_child_index;

	if (object->physlib_component_index == NONE)
	{
		physlib_memory_relieve_pressure();
		physlib_object_attach(object_index);
		physlib_recover_pending_islands();
		physlib_memory_relieve_pressure();
	}
	while (child_index != NONE)
	{
		s_physics_object *child = physics_object_get(child_index);

		if (child_index == starting_parent_index)
		{
			break;
		}
		physlib_object_attach_recursive(starting_parent_index, child_index);
		child_index = child->next_sibling_index;
	}
}

/* Rebuilds the component's bodies with the supplied flags while keeping its slot.
   Bodies return to the world only if the component was in it before the rebuild. */
// @retail 0x1c3770
void __stdcall physlib_object_rebuild_component(long object_index, dword flags)
{
	s_physics_object *object = physics_object_get(object_index);

	if (object->physlib_component_index != NONE)
	{
		s_physlib_component_flags *component = physlib_component_flags_get(object->physlib_component_index);
		bool was_in_world = TEST_FIELD_BIT(component->is_in_world);

		if (was_in_world)
		{
			physlib_component_remove_from_world((s_physlib_component *)component);
		}
		physlib_component_release_bodies((s_physlib_component *)component);
		component->flags = flags;
		physlib_component_build_for_object(object->physlib_component_index);
		if (was_in_world)
		{
			physlib_component_add_to_world((s_physlib_component *)component);
		}
	}
}

// Rebuilds the physics component when the object enters the active set if the object
// was outside that set when the component was last built.
// @retail 0x1c3850
void physlib_object_on_activation(long object_index)
{
	s_physics_object *object = physics_object_get(object_index);

	if (object->physlib_component_index != NONE &&
		!TEST_FIELD_BIT(physlib_component_flags_get(object->physlib_component_index)->was_active_at_build))
	{
		physlib_object_rebuild_component(object_index, 0);
	}
}

// Rebuilds the bodies of a component that uses a physics model if a new version of a model region
// (a permutation) changes its physics index.
// Supply each region's old permutation index or NONE in previous. Unmapped versions count as NONE for physics.
// @retail 0x1c54b0
void physlib_object_on_permutation_change(char const *previous, long object_index)
{
	s_physics_object *object = physics_object_get(object_index);

	if (object->physlib_component_index != NONE &&
		TEST_FIELD_BIT(physlib_component_flags_get(object->physlib_component_index)->uses_physics_model))
	{
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
		s_model_view *model = (s_model_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		char const *current = (char const *)object + object->region_permutations_offset;
		long i;

		for (i = 0; i < model->region_count; i++)
		{
			s_model_region_view const *region = &model->regions[i];

			if (previous[i] == current[i])
				continue;
			if (previous[i] == NONE || current[i] == NONE)
			{
				if (region->permutations[previous[i] == NONE ? current[i] : previous[i]].physics_permutation_index == NONE)
					continue;
			}
			else if (region->permutations[previous[i]].physics_permutation_index ==
				region->permutations[current[i]].physics_permutation_index)
				continue;
			physlib_object_rebuild_component(object_index, 0);
			break;
		}
	}
}

/* Puts to sleep each active island whose entities all belong to objects at rest (is_at_rest).
   The last active island fills the vacated slot, so the loop looks at that slot again. */
// @retail 0x1c50c0
void physlib_deactivate_sleeping_islands(void)
{
	long island_index;

	for (island_index = 0; island_index < g_physics_simulation_world->m_island_count; )
	{
		c_physlib_body_group *island = g_physics_simulation_world->m_islands[island_index];
		long entity_count = island->m_entity_count;
		long count = 0;
		bool removed = false;
		long i;

		for (i = 0; i < entity_count; i++)
		{
			long component_index = physlib_entity_property_get(island->m_entities[i], PHYSLIB_PROPERTY_COMPONENT_INDEX);

			if (component_index != NONE &&
				physics_object_get(physlib_component_flags_get(component_index)->object_index)->is_at_rest)
			{
				count++;
			}
		}
		if (count == entity_count)
		{
			g_physics_simulation_world->physlib_world_deactivate_island(island);
			removed = true;
		}
		island_index += !removed;
	}
}

// Gives every eligible object a new physics component.
// The caller must dispose of any old components and enable component creation first.
// Clears old indices without releasing components, puts resting islands to sleep
// and records the tick for the collision damage check (physlib_is_rebuild_recent).
// @retail 0x1c2a10
void physlib_objects_rebuild(void)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;

	object_iterator_new(&state.iterator, k_object_iterator_all_types, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		physics_object_get(state.iterator.object_index)->physlib_component_index = NONE;
	}
	object_iterator_new(&state.iterator, k_object_iterator_all_types, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		long object_index = state.iterator.object_index;

		if (physics_object_get(object_index)->physlib_component_index == NONE)
		{
			physlib_memory_relieve_pressure();
			physlib_object_attach(object_index);
			physlib_recover_pending_islands();
			physlib_memory_relieve_pressure();
		}
	}
	physlib_deactivate_sleeping_islands();
	g_physlib_objects_rebuild_time = g_game_time_globals->game_time;
}

#define k_physlib_world_entity_eviction_target 0x34e
// As a signed long this is the lowest value, below every possible constraint count, including zero.
#define k_physlib_initial_constraint_count 0x80000000

// Each attempt admits the kinds of object before it as well. Garbage is debris that waits for cleanup.
enum
{
	_physlib_evict_garbage = 0,
	_physlib_evict_crates = 1,
	_physlib_evict_uncontrolled_units = 2,
	k_physlib_eviction_attempts = 3
};

// Evicts objects until the world holds 846 entities or fewer. Insertion calls this when there are already 850,
// and component_index spares the component that is coming in. Fixed and inactive islands come first.
// A client copy (an object that the host controls) is only rebuilt with fixed motion, which can leave the count
// unchanged. The console retries a failed final search. The PC skips nested calls and stops on that failure or
// after 32 evictions that make no room.
// @retail 0x1c51c0
void physlib_enforce_entity_limit(long component_index)
{
	bool search_active_islands = false;
	long attempt = _physlib_evict_garbage;
	PORT_ONLY(c_physlib_making_room room;)
	PORT_LEAVE_IF(room.is_nested());

	while (g_physlib_world_entity_count > k_physlib_world_entity_eviction_target)
	{
		PORT_ONLY(room.begin_attempt();)
		if (!physlib_evict_object(attempt, search_active_islands, /* include_inactive_objects */ false,
			/* include_client_copies */ true, component_index))
		{
			if (attempt < _physlib_evict_uncontrolled_units)
			{
				attempt++;
			}
			else if (!search_active_islands)
			{
				search_active_islands = true;
				attempt = _physlib_evict_garbage;
			}
			PORT_ONLY(else break;)
		}
		PORT_ONLY(else if (room.is_stuck()) break;)
	}
	PORT_ONLY(if (g_physlib_world_entity_count > k_physlib_world_entity_eviction_target)
		port_game_note("this level has more than 846 solid bodies at once, and none of them may go: they all stay");)
}

// The object flags at the start of s_object_common_datum, with the bit for debris on the garbage list.
struct s_physics_object_flags_view
{
	byte unknown000[4];
	dword unknown004_0 : 14;
	dword is_on_garbage_list : 1;
	dword unknown004_15 : 17;
};

/* The globals tag supplies the optional effect played at the center of an evicted object's bounds. */
struct s_physics_effect_globals
{
	byte unknown0[4];
	long effect_index;
};

#include "effect_new_from_impact.h"
#include "effect_instances.h"
#include "unit_record.h"

// Returns the owner's object index if this attempt may evict it, otherwise NONE. Spares the excluded component.
// Attempts 0, 1 and 2 successively admit garbage, crates and bipeds and vehicles without a player.
// The flags admit inactive objects and client copies, respectively.
// @retail 0x1c3f30
long physlib_entity_get_eviction_candidate(c_physlib_entity_view *entity, long attempt, bool include_inactive_objects,
	bool include_client_copies, long excluded_component_index)
{
	long first_component_index = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	long result = NONE;

	if (first_component_index != NONE)
	{
		// The repeated property lookup matches the original's code.
		long component_index = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);

		if (component_index != excluded_component_index)
		{
			long object_index = physlib_component_flags_get(component_index)->object_index;

			if (!simulation_object_is_client_copy(object_index) || include_client_copies)
			{
				s_physics_object_header *header = physics_object_header_get(object_index);
				bool on_garbage_list = TEST_FIELD_BIT(((s_physics_object_flags_view *)header->object)->is_on_garbage_list);

				if (include_inactive_objects || (header->flags & k_object_header_active))
				{
					if (on_garbage_list)
					{
						result = object_index;
					}
					else if ((1 << header->type) & k_object_unit_mask)
					{
						if (attempt >= _physlib_evict_uncontrolled_units &&
							((s_unit_record *)physics_object_get(object_index))->controlling_player == NONE)
						{
							result = object_index;
							goto done;
						}
					}
					else if (((1 << header->type) & k_object_crate_flag) && attempt >= _physlib_evict_crates)
					{
						result = object_index;
					}
				}
			}
		}
	}
done:
	return result;
}

// What physlib_evict_object keeps while it searches. The flag is the last byte of its word.
struct s_physlib_eviction_search
{
	byte pad00[3];
	bool did_evict;
	long largest_constraint_count;
	long candidate_object_index;
	s_physlib_groups *islands;
	long island_index;
};

// Evicts the eligible object whose body has the longest constraint list. The first of equals wins.
// The object loses its component and receives a deletion request. A client copy is rebuilt with fixed motion instead.
// Returns true in both cases, even if the entity count stays the same, and false if no candidate qualifies.
// A constraint, such as a joint or a contact, ties two bodies together. Cleared slots in a constraint list count
// until compaction. The inactive pass starts with the fixed island.
// @retail 0x1c4040
bool physlib_evict_object(long attempt, bool search_active_islands, bool include_inactive_objects,
	bool include_client_copies, long excluded_component_index)
{
	s_physlib_eviction_search search;
	c_physlib_world *world = (c_physlib_world *)g_physics_simulation_world;
	search.islands = search_active_islands ? &world->active_islands : &world->inactive_islands;
	search.largest_constraint_count = k_physlib_initial_constraint_count;
	search.candidate_object_index = NONE;
	search.did_evict = false;
	long i;

	// The inactive search starts with bodies fixed in place.
	if (!search_active_islands)
	{
		// Reading the fixed island through the global matches the original's code.
		c_physlib_body_group *island = ((c_physlib_world *)g_physics_simulation_world)->fixed_island_bodies;

		for (i = 0; i < island->m_entity_count; i++)
		{
			c_physlib_entity_view *entity = island->m_entities[i];
			long constraint_count = ((c_physlib_entity_constraint_list *)entity)->constraints.size;

			if (constraint_count > search.largest_constraint_count)
			{
				long object_index = physlib_entity_get_eviction_candidate(
					entity, attempt, include_inactive_objects, include_client_copies, excluded_component_index);

				if (object_index != NONE)
				{
					search.largest_constraint_count = constraint_count;
					search.candidate_object_index = object_index;
				}
			}
		}
	}
	// Only a longer constraint list can displace the current candidate.
	for (search.island_index = 0; search.island_index < search.islands->size; search.island_index++)
	{
		c_physlib_body_group *island = search.islands->data[search.island_index];

		for (i = 0; i < island->m_entity_count; i++)
		{
			c_physlib_entity_view *entity = island->m_entities[i];
			long constraint_count = ((c_physlib_entity_constraint_list *)entity)->constraints.size;

			if (constraint_count > search.largest_constraint_count)
			{
				long object_index = physlib_entity_get_eviction_candidate(
					entity, attempt, include_inactive_objects, include_client_copies, excluded_component_index);

				if (object_index != NONE)
				{
					search.largest_constraint_count = constraint_count;
					search.candidate_object_index = object_index;
				}
			}
		}
	}
	if (search.candidate_object_index != NONE)
	{
		s_physics_effect_globals *effect = g_globals_tag->physics_effect;
		s_physics_object *object;
		bool still_active;

		// Client copies become fixed in place.
		if (simulation_object_is_client_copy(search.candidate_object_index))
		{
			physics_object_get(search.candidate_object_index)->flags |= (long)k_physlib_object_fixed_motion_flag;
			physlib_object_rebuild_component(search.candidate_object_index, 0);
		}
		else
		{
			// An optional impact effect marks the center of the object's bounds before removal. The default mode gives
			// unknown marker names no fallback. Forced creation starts the effect even if its tag is deterministic.
			object = physics_object_get(search.candidate_object_index);
			if (effect->effect_index != NONE)
			{
				effect_new_from_impact(&((s_object_common_datum *)object)->bounds_center,
					&((s_object_common_datum *)object)->forward,
					g_real_math_up3d, effect->effect_index, _impact_effect_mode_default, _effect_mode_force_creation);
			}
			object = physics_object_get(search.candidate_object_index);
			if (object->physlib_component_index != NONE)
			{
				physlib_component_remove_from_world((s_physlib_component *)physlib_component_flags_get(object->physlib_component_index));
			}
			object->is_physics_active = false;
			// The second read after clearing the flag matches the original's code.
			still_active = TEST_FIELD_BIT(physics_object_get(search.candidate_object_index)->is_physics_active);
			if (still_active)
			{
				physlib_memory_relieve_pressure();
			}
			physlib_object_detach(search.candidate_object_index);
			if (still_active)
			{
				physlib_recover_pending_islands();
				physlib_memory_relieve_pressure();
			}
			object_request_deletion(search.candidate_object_index);
		}
		search.did_evict = true;
	}
	return search.did_evict;
}

// Releases the target's component and removes its owner and the target from the object count
// if they were counted. They can be the same object. Clearing the count flag on the first
// visit prevents a second decrement.
PRIVATE __forceinline void physlib_object_release_component(long target_index)
{
	s_physlib_object *target = physlib_object_get(target_index);
	if (target->physlib_component_index != NONE)
	{
		long component_index = target->physlib_component_index;
		s_physlib_component *component = physlib_component_get(component_index);
		long owner_index = component->object_index;
		component->~s_physlib_component();
		record_pool_release(g_physlib_components, component_index);
		s_physlib_object *owner = physlib_object_get(owner_index);
		if (TEST_FIELD_BIT(owner->is_counted_in_physlib_object_count))
		{
			owner->is_counted_in_physlib_object_count = 0;
			--*g_physlib_object_count;
		}
		target->physlib_component_index = NONE;
	}
	target = physlib_object_get(target_index);
	if (TEST_FIELD_BIT(target->is_counted_in_physlib_object_count))
	{
		target->is_counted_in_physlib_object_count = 0;
		--*g_physlib_object_count;
	}
}

/* Returns the rigid body that owns the collision record, or null for other kinds of owners.
   An island pair points to the record's sweep_box_index, not to its start. */
PRIVATE __forceinline c_physlib_rigid_body_view *physlib_collidable_get_body(byte *sweep_handle)
{
	s_contact_body_view *owner = (s_contact_body_view *)(sweep_handle - (long)offsetof(s_contact_body_view, sweep_box_index));
	long owner_kind = owner->type;
	return owner_kind == _physlib_collidable_kind_rigid_body ? (c_physlib_rigid_body_view *)owner->entity : NULL;
}

enum { k_dynamic_pair_limit = 24 };

// Removes at most one object per visited active island with over 24 dynamic body pairs.
// The attempts admit more kinds of object each time and stop at the first that finds one. Client copies are exempt.
// The pass skips any island moved into an emptied island's slot.
// @retail 0x1c4260
void physlib_trim_crowded_islands()
{
	/* The const read keeps the flag store before the island count load to match the original's code. */
	if (g_physics_simulation_world && !*(bool const *)&g_physlib_cleanup_in_progress)
	{
		g_physlib_cleanup_in_progress = true;
		for (long island_index = 0; island_index < g_physics_simulation_world->m_island_count; ++island_index)
		{
			c_physlib_body_group *island = g_physics_simulation_world->m_islands[island_index];

			long dynamic_pairs = ((c_physlib_simulation_island *)island)->agents.size;
			if (dynamic_pairs > (int)k_dynamic_pair_limit)
			{
				for (long pair_index = 0; pair_index <
					((c_physlib_simulation_island *)island)->agents.size; ++pair_index)
				{
					// Overlapping boxes count even without a collision agent.
					s_physlib_island_agent_entry *pair =
						&((c_physlib_simulation_island *)island)->agents.data[pair_index];
					c_physlib_rigid_body_view *first_body = physlib_collidable_get_body((byte *)pair->first);
					c_physlib_rigid_body_view *second_body = physlib_collidable_get_body((byte *)pair->second);
					// A fixed or keyframed body on either side excludes the pair from the count.
					if (first_body->m_motion->kind_code() == _physlib_motion_kind_fixed || first_body->m_motion->kind_code() == _physlib_motion_kind_keyframed ||
						second_body->m_motion->kind_code() == _physlib_motion_kind_fixed || second_body->m_motion->kind_code() == _physlib_motion_kind_keyframed)
						--dynamic_pairs;
				}
				if (dynamic_pairs > (int)k_dynamic_pair_limit)
				{
					// Each attempt keeps the object of the eligible body with the longest constraint list.
					long selected_object_index;
					for (long attempt = _physlib_evict_garbage; attempt < k_physlib_eviction_attempts; ++attempt)
					{
						long largest_constraint_count = k_physlib_initial_constraint_count;
						selected_object_index = NONE;
						for (long entity_index = 0; entity_index < island->m_entity_count; ++entity_index)
						{
							c_physlib_entity_view *entity = island->m_entities[entity_index];
							long constraint_count = ((c_physlib_entity_constraint_list *)entity)->constraints.size;
							if (constraint_count > largest_constraint_count)
							{
								long candidate_object_index = physlib_entity_get_eviction_candidate(entity, attempt,
									/* include_inactive_objects */ true, /* include_client_copies */ false, NONE);
								if (candidate_object_index != NONE)
								{
									largest_constraint_count = constraint_count;
									selected_object_index = candidate_object_index;
								}
							}
						}
						if (selected_object_index != NONE)
							break;
					}

					// The optional effect plays before the object leaves physics and the game requests its deletion.
					if (selected_object_index != NONE)
					{
						s_physics_effect_globals *effects = g_globals_tag->physics_effect;
						s_physics_object *owner = physics_object_get(selected_object_index);
						if (effects->effect_index != NONE)
							effect_new_from_impact(&((s_object_common_datum *)owner)->bounds_center,
								&((s_object_common_datum *)owner)->forward, g_real_math_up3d, effects->effect_index,
								_impact_effect_mode_default, _effect_mode_force_creation);
						owner = physics_object_get(selected_object_index);
						if (owner->physlib_component_index != NONE)
							physlib_component_remove_from_world((s_physlib_component *)physlib_component_flags_get(owner->physlib_component_index));
						owner->is_physics_active = false;
						// The second read after clearing the flag matches the original's code.
						bool still_active = TEST_FIELD_BIT(physics_object_get(selected_object_index)->is_physics_active);
						if (still_active)
							physlib_memory_relieve_pressure();
						physlib_object_release_component(selected_object_index);
						if (still_active)
						{
							physlib_recover_pending_islands();
							physlib_memory_relieve_pressure();
						}
						object_request_deletion(selected_object_index);
					}
				}
			}
		}
		g_physlib_cleanup_in_progress = false;
	}
}

// Requests an update after physics for the outermost parent of the entity's object, or for the object itself if
// unattached. Does nothing if the component has left the world. An inactive root gets no update, but the game still
// tries to wake the units attached to it. The console assumes the entity still has a component.
// @retail 0x1c4a20
void physlib_entity_request_late_update(c_physlib_entity_view const *entity)
{
	long component_index = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	// Memory cleanup can remove a sleeping body's component before this step's late updates.
	// The console passes NONE to physlib_component_get, which masks it to slot 0xffff.
	PORT_LEAVE_IF(component_index == NONE);
	s_physlib_component *component = physlib_component_get(component_index);
	if (TEST_FIELD_BIT(component->is_in_world))
		object_request_late_update(component->object_index);
}

// The box of a sweep, s_physlib_sweep_box_cast in physlib_sweep_casts.cpp. Its center travels from lower to upper.
struct s_world_bounds_query
{
	s_physlib_vector4 lower;
	s_physlib_vector4 upper;
	s_physlib_vector4 half_extent;
	long axes; // Address of the axis lists. Zero selects the world's full sweep.
};

// The world's search for overlapping bounding boxes (c_physlib_axis_sweep). The slots stand for its other methods.
class c_world_bounds_search
{
public:
	virtual void destructor_slot() = 0;
	virtual void add_box_slot() = 0;
	virtual void insert_boxes_slot() = 0;
	virtual void remove_box_slot() = 0;
	virtual void remove_boxes_slot() = 0;
	virtual void move_boxes_slot() = 0;
	virtual void reorder_boxes_slot() = 0;
	virtual void get_all_bounds_slot() = 0;
	virtual void get_owner_bounds_slot() = 0;
	virtual void query_bounds_slot() = 0;
	virtual void shift_endpoints_slot() = 0;
	virtual void shift_origin_slot() = 0;
	virtual void cast_rays_slot() = 0;
	virtual void maximum_endpoint_bytes_slot() = 0;
	virtual void collect_endpoints_slot() = 0;
	virtual void search(s_world_bounds_query const *query, c_bounds_search_callback *callback) = 0;
};

// Wakes eligible objects near a broken surface by sweeping a box the size of its bounds.
// The center travels from the minimum to the maximum corner.
// Bounds give a minimum and maximum for X, then Y, then Z.
// @retail 0x1c55e0
void physlib_wake_objects_in_bounds(real const *bounds)
{
	s_world_bounds_query query;
	query.lower.set(bounds[0], bounds[2], bounds[4]);
	query.upper.set(bounds[1], bounds[3], bounds[5]);
	query.axes = 0;
	__m128 half = _mm_set_ss(0.5f);
	query.half_extent.m_quad = _mm_mul_ps(_mm_shuffle_ps(half, half, k_shuffle_splat_x),
		_mm_sub_ps(query.upper.m_quad, query.lower.m_quad));
	c_world_contact_update callback;
	((c_world_bounds_search *)((c_physlib_world *)g_physics_simulation_world)->broadphase)->search(&query, &callback);
}

// A shape made of several children. A key selects the child, which some shapes build in the buffer.
// The slots stand for the methods that this file does not call.
class c_contact_shape_container
{
public:
	virtual void destructor_slot() = 0;
	virtual void copy_name_slot() = 0;
	virtual void set_name_slot() = 0;
	virtual void get_type_descriptor_slot() = 0;
	virtual void add_referenced_object_slot() = 0;
	virtual void shape_kind_slot() = 0;
	virtual void get_bounds_slot() = 0;
	virtual void maximum_projection_slot() = 0;
	virtual void cast_ray_slot() = 0;
	virtual void collect_ray_hits_slot() = 0;
	virtual void child_count_slot() = 0;
	virtual void first_key_slot() = 0;
	virtual void next_key_slot() = 0;
	virtual c_contact_shape_view *child(long key, void *buffer) = 0;
};

// The part of the level's collision filter that tests a body against one child of the other body's shape.
class c_contact_rule_filter
{
public:
	virtual c_physlib_boolean accepts(void const *query, s_contact_body_view const *first_body, s_contact_body_view const *second_body,
		c_contact_shape_container *container, long key);
};

/* Returns true if the material excludes contact with the level's fixed body.
   Returning the material flag in a separate record matches the original's code. */
PRIVATE __forceinline c_physlib_boolean material_excludes_bsp_contact(s_shape_material const *material)
{
	c_physlib_boolean result;
	result.m_bool = material->flags & k_physlib_material_excludes_bsp_flag;
	return result;
}

// Returns true if the first body can collide with the selected shape of the second body.
// A key of NONE selects the second body's own shape. A material flag can exclude a convex shape
// from contact with the fixed BSP body. Otherwise the two root bodies' collision group keys decide.
// @retail 0x1c32d0
c_physlib_boolean c_contact_rule_filter::accepts(void const *query, s_contact_body_view const *first_body, s_contact_body_view const *second_body,
	c_contact_shape_container *container, long key)
{
	// A collection can build the selected child in this temporary buffer.
	__m128 buffer[k_physlib_collection_child_buffer_vectors];
	s_contact_body_view const *root = first_body;
	while (root->parent)
		root = root->parent;
	if ((c_physlib_entity_view *)g_physlib_bsp_rigid_body == root->entity)
	{
		c_contact_shape_view *shape = key != NONE ? container->child(key, buffer) : second_body->get_shape();
		// The transform and swept shape store different child pointer types.
		// Both children expose the common shape fields used by the material test.
		if (shape->type() == _physlib_shape_type_transform)
			shape = (c_contact_shape_view *)((c_physlib_transform_shape *)shape)->child;
		if (shape->type() == _physlib_shape_type_convex_sweep)
			shape = (c_contact_shape_view *)((c_physlib_swept_shape *)shape)->child;
		// Surfaces and user data values 0 through 16 carry no material pointer.
		if (shape->type() != _physlib_shape_type_surface && physlib_shape_is_convex((c_physlib_shape_view *)shape))
		{
			if (shape->user_data().value && PIN(shape->user_data().value, c_contact_shape_view::k_shape_user_data_minimum_number,
				c_contact_shape_view::k_shape_user_data_maximum_number) != shape->user_data().value)
			{
				if (material_excludes_bsp_contact(shape->user_data().material).m_bool)
				{
					root = first_body;
					while (root->parent)
						root = root->parent;
					c_physlib_rigid_body_view *rigid_body = root->type == _physlib_collidable_kind_rigid_body ? (c_physlib_rigid_body_view *)root->entity : NULL;
					if (rigid_body && rigid_body->m_motion->kind_code() == _physlib_motion_kind_fixed)
					{
						c_physlib_boolean result;
						result.m_bool = 0;
						return result;
					}
				}
			}
		}
	}
	s_contact_body_view const *second_root = second_body;
	while (second_root->parent)
		second_root = second_root->parent;
	long second_filter_key = second_root->filter_key;
	root = first_body;
	while (root->parent)
		root = root->parent;
	// This collection filter follows the reference-counted base and the body filter.
	return ((c_physlib_group_filter_reference_base *)((byte *)this -
		(long)(sizeof(c_physlib_group_filter_reference_base) + sizeof(pair_object_filter))))->accepts(
		root->filter_key, second_filter_key);
}

// Returns true if the level collision filter allows the first body to collide with the selected
// child of the second body. A key of NONE selects the second body's own shape.
c_physlib_boolean c_physlib_bsp_collision_filter::physlib_mask_filter_test_child(
	s_physlib_collision_dispatcher const *const *query, s_physlib_filtered_shape_chain const *first_body,
	long second_body_address, c_physlib_filtered_collection const *container, long key)
{
	pair_collection_filter *collection = this;
	return ((c_contact_rule_filter *)collection)->c_contact_rule_filter::accepts(query,
		(s_contact_body_view const *)first_body, (s_contact_body_view const *)second_body_address,
		(c_contact_shape_container *)container, key);
}

PRIVATE inline void contact_vector_set(vector3f *out, real i, real j, real k)
{
	out->i = i;
	out->j = j;
	out->k = k;
}

// Copies the three spatial components of a velocity from the physics library.
PRIVATE inline void contact_motion_vector(vector3f *out, s_physlib_vector4 const *value)
{
	contact_vector_set(out, (*value)(0), (*value)(1), (*value)(2));
}

#define k_physlib_minimum_acceleration_scale 0.001f

// Pushes and spins the movable bodies of an object, or of its root (the outermost parent) if it is attached.
// Both the object and its root need components. Only a hit on the root itself can select one body by node.
// Rotation lock permits only a linear push.
// Returns true if the main body is among the movable bodies hit. It then writes the owner and both velocities,
// even with no changes requested. False leaves the outputs alone, but other bodies can change.
// @retail 0x1c4c50
bool __stdcall physlib_object_apply_impulse(long object_index, long node_index, point3f const *point,
	vector3f const *velocity_change, vector3f const *spin,
	long *owner_index_out, vector3f *linear_velocity_out, vector3f *angular_velocity_out)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_common_datum *object = headers[object_index & k_object_pool_index_mask].object;
	bool result = false;
	if (object->physlib_component_index != NONE)
	{
		long root_index = object_get_root(object_index);
		s_object_common_datum *root = headers[root_index & k_object_pool_index_mask].object;
		/* Grouping the counter with the changes makes it reload after the impulse call, as in the original. */
		struct
		{
			vector3f velocity_change;
			vector3f spin;
			long i;
		} changes;
		if (velocity_change)
			changes.velocity_change = *velocity_change;
		if (spin)
			changes.spin = *spin;
		if (root->physlib_component_index != NONE)
		{
			s_physlib_component *component = physlib_component_get(root->physlib_component_index);
			if (root_index != object_index)
			{
				// For an attached object, both changes use the root's acceleration scale divided by the
				// object's scale. A scale of 0.001 or less on the object leaves the changes alone.
				s_object_definition const *definition =
					(s_object_definition const *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
				if (definition->acceleration_scale > k_physlib_minimum_acceleration_scale)
				{
					s_object_definition const *root_definition =
						(s_object_definition const *)g_tag_instances[root->definition_index & k_tag_index_mask].bytes;
					real scale = root_definition->acceleration_scale / definition->acceleration_scale;
					if (velocity_change)
					{
						changes.velocity_change.i *= scale;
						changes.velocity_change.j *= scale;
						changes.velocity_change.k *= scale;
					}
					if (spin)
					{
						changes.spin.i *= scale;
						changes.spin.j *= scale;
						changes.spin.k *= scale;
					}
				}
			}

			// Wake the sleeping component's bodies in the world except those on the fixed island.
			if (!physlib_component_any_rigid_body_active(component))
				physlib_component_rigid_bodies_activate(component);
			long indices[k_maximum_model_rigid_bodies];
			long count;

			// A node can limit the hit to one body.
			if (node_index != NONE && root_index == object_index)
			{
				long index = physlib_component_find_node_body(root_index, node_index);
				if (index != NONE)
				{
					count = 1;
					indices[0] = index;
					goto selected;
				}
			}
			long body_count;
			body_count = component->rigid_bodies.size;
			for (long i = 0; i < body_count; ++i)
				indices[i] = i;
			count = body_count;

selected:
			for (changes.i = 0; changes.i < count; ++changes.i)
			{
				long index = indices[changes.i];
				c_physlib_rigid_body_view *body = physlib_component_rigid_body_get(index, component);
				if (!body->m_fixed && body->m_motion->kind_code() != _physlib_motion_kind_keyframed)
				{
					// An off-center push can also turn the body.
					if (point && velocity_change && !TEST_FIELD_BIT(component->is_rotation_locked))
					{
						physlib_component_rigid_body_point_impulse_apply(index, component, point, &changes.velocity_change);
					}
					else if (velocity_change)
						component->rigid_body_linear_velocity_change(index, &changes.velocity_change);
					// Rotation lock also suppresses the torque from spin.
					if (spin && !TEST_FIELD_BIT(component->is_rotation_locked))
						component->rigid_body_torque_add(index, &changes.spin);
					// Each velocity reads as zero if the main body is fixed at that read.
					if (physlib_component_main_rigid_body_index_get(component) == index)
					{
						*owner_index_out = component->object_index;
						body = physlib_component_rigid_body_get(index, component);
						if (!body->m_fixed)
							contact_motion_vector(linear_velocity_out, &body->m_motion->m_linear_velocity);
						else
							*linear_velocity_out = *g_real_math_zero_vector3d;
						body = physlib_component_rigid_body_get(index, component);
						if (!body->m_fixed)
							contact_motion_vector(angular_velocity_out, &body->m_motion->m_angular_velocity);
						else
							*angular_velocity_out = *g_real_math_zero_vector3d;
						result = true;
					}
				}
			}
		}
	}
	return result;
}

c_physlib_reference_counted *g_physlib_island_listener;
c_physlib_reference_counted *g_physlib_overlap_listener;

// Releases the game's physics world and its island and overlap listeners.
// The island listener leaves first. The overlap listener keeps a reference until it receives
// the world destruction event, so the game drops its own reference last.
// @retail 0x1c34a0
void physlib_world_dispose(void)
{
	if (g_physlib_island_listener)
	{
		((c_physlib_world_island_listener_list *)g_physics_simulation_world)->remove(g_physlib_island_listener);
		delete g_physlib_island_listener;
		g_physlib_island_listener = NULL;
	}
	physlib_reference_remove((c_physlib_reference_counted *)g_physics_simulation_world);
	g_physics_simulation_world = NULL;
	physlib_reference_remove(g_physlib_overlap_listener);
	g_physlib_overlap_listener = NULL;
}

#include <float.h>

#include "physlib_query_volume_access.h"
#include "physlib_world_query_bounds.h"

// This view of c_contact_query_transform_info leaves inlining of the destructor to the compiler to match
// the original's code.
#define c_contact_query_world_transform_info_view c_contact_query_transform_info
struct c_contact_query_world_transform_info_view
{
	long collision_filter;
	void *collision_shape;
	byte broadphase_type;
	byte pad09[3];
	s_physlib_array properties;
	byte transform_alignment_padding[8];
	s_physlib_pose transform;
	c_contact_query_world_transform_info_view();
	~c_contact_query_world_transform_info_view()
	{
		if (!(properties.capacity_and_flags & k_physlib_array_unowned_flag))
			g_physlib_memory_allocator->release_block((long)properties.data,
				(properties.capacity_and_flags & k_physlib_array_capacity_mask) * (long)sizeof(s_physlib_description_property),
				k_physlib_array_block_tag);
	}
};
#undef c_contact_query_world_transform_info_view

// This view omits the base and body list to match the original's code. The full layout is in
// physlib_transform_query_volume.h, 0xd0 bytes with the virtual table pointer. The compiler adds
// that pointer to this class too, so the array stands for the rest.
#define c_contact_query_transform_volume_storage_view c_contact_query_transform_volume
class c_contact_query_transform_volume_storage_view
{
public:
	c_contact_query_transform_volume_storage_view(c_contact_query_transform_info const *info);
	virtual ~c_contact_query_transform_volume_storage_view();
	byte volume_after_table_pointer[0xd0 - 4];
	static void *operator new(size_t size) { return contact_query_allocate(size); }
};
#undef c_contact_query_transform_volume_storage_view
CHECK_SIZE(c_contact_query_transform_volume, 0xd0);

PRIVATE __forceinline void contact_query_center(s_object_common_datum const *object, point3f *center)
{
	*center = object->bounds_center;
}

// Wakes nonfixed bodies whose bounding boxes overlap a box around the object.
// The box extends two contact margins beyond the object's radius in each direction.
// @retail 0x1c5710
void physlib_object_wake_neighbors(long object_index)
{
	c_contact_query_bounds_info info;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	point3f center;
	contact_query_center(object, &center);
	real radius = g_physlib_contact_margin * 2.0f + object->bounds_radius;
	info.minimum.set(center.x - radius, center.y - radius, center.z - radius);
	info.maximum.set(center.x + radius, center.y + radius, center.z + radius);
	c_contact_query_bounds_volume *volume = new c_contact_query_bounds_volume(&info);
	((c_contact_query_world *)g_physics_simulation_world)->add(volume);
	for (long i = 0; i < volume->overlapping_bodies.size; ++i)
	{
		s_contact_body_view *body = volume->overlapping_bodies.data[i];
		if (body->type == _physlib_collidable_kind_rigid_body && body->entity &&
			!((c_physlib_rigid_body_view *)body->entity)->m_fixed)
			((c_physlib_rigid_body_view *)body->entity)->activate();
	}
	((c_contact_query_world *)g_physics_simulation_world)->remove(volume);
	physlib_reference_remove((c_physlib_reference_counted *)volume);
}

static inline void physlib_from_vector3d(s_physlib_vector4 *physlib_vector, vector3f const *vector)
{
	physlib_vector->set(vector->i, vector->j, vector->k);
}

// Converts the game axes and position to a transform of the physics library for the contact query.
static inline void component_matrix_frame(transform4x3f const *matrix, s_physlib_pose *frame)
{
	physlib_from_vector3d(&frame->m_rotation.m_col0, &matrix->forward);
	physlib_from_vector3d(&frame->m_rotation.m_col1, &matrix->left);
	physlib_from_vector3d(&frame->m_rotation.m_col2, &matrix->up);
	s_physlib_vector4 position;
	physlib_from_vector3d(&position, (vector3f const *)&matrix->position);
	frame->m_translation = position;
}

// Returns true if the shape would penetrate a rigid body at the proposed pose. A mere touch may go unreported.
// Bodies of excluded_component do not count, and NONE excludes no component. A shape whose material has a contact
// exclusion code does not count either (see c_contact_exclusion::hit).
// filter is the shape's own collision filter key.
// @retail 0x1c5210
bool physlib_shape_has_contact(transform4x3f const *matrix, void *shape, long excluded_component, long filter)
{
	// Taking these parameter addresses matches the original's code.
	(void)&shape;
	(void)&excluded_component;
	(void)&filter;
	c_contact_query_transform_info info;
	c_contact_exclusion callback;
	callback.found_other = false;
	callback.excluded_component = excluded_component;
	info.collision_shape = shape;
	info.collision_filter = filter;
	component_matrix_frame(matrix, &info.transform);
	c_contact_query_transform_volume *volume = new c_contact_query_transform_volume(&info);
	// Mask exceptions during the query, then clear flags and restore default floating-point control.
	_control87(k_fpu_default_control, k_fpu_exception_mask);
	_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
	((c_contact_query_world *)g_physics_simulation_world)->add(volume);
	((c_contact_query_dispatch *)volume)->query_penetrations(&callback);
	bool result = callback.found_other;
	((c_contact_query_world *)g_physics_simulation_world)->remove(volume);
	_mm_setcsr(_mm_getcsr() & k_sse_clear_exception_flags_mask);
	_clearfp();
	_control87(k_fpu_default_control, k_fpu_all_control_mask);
	physlib_reference_remove((c_physlib_reference_counted *)volume);
	return result;
}

short g_physlib_entity_iteration_depth;

// The physics library's allocator with its statistics method. The game allocator leaves that method empty.
// The slots stand for its other methods.
class c_physics_statistics_allocator
{
public:
	virtual void allocate_slot() = 0;
	virtual void deallocate_slot() = 0;
	virtual void allocate_aligned_slot() = 0;
	virtual void deallocate_aligned_slot() = 0;
	virtual void allocate_block_slot() = 0;
	virtual void release_block_slot() = 0;
	virtual void print_statistics_slot() = 0;
	virtual void statistics(long *result) = 0;
};

/* Returns the bytes used for debug storage in the startup pool or the first overflow pool. */
static inline long fixed_memory_debug_size(s_physlib_fixed_pool_statistics const *statistics)
{
	return statistics->debug_size;
}

#define k_physlib_memory_total_kb 1045.109375
#define BYTES_TO_KB(bytes) ((real)(bytes) / 1024.0f)

/* Formats statistics on simulation islands, entities, memory pools and component storage.
   The report counts active, inactive and fixed entities separately. For each kind of component
   storage it gives the total in kilobytes and the largest amount used by one component in bytes.
   The flags argument is unused. The game formats each line through physlib_printf without displaying it. */
// @retail 0x1c4590 standard
void __stdcall physlib_report_statistics(long flags)
{
	c_physlib_world *world = (c_physlib_world *)g_physics_simulation_world;
	c_physics_statistics_allocator *allocator = (c_physics_statistics_allocator *)g_physlib_memory_allocator;
	long active_islands = world->active_islands.size;
	long inactive_islands = world->inactive_islands.size;
	long fixed_entities = world->fixed_island_bodies->m_entity_count;
	long allocator_statistics[k_physlib_pool_statistics_count];
	long active_entities = 0, inactive_entities = 0;
	allocator->statistics(allocator_statistics); // The report never reads these numbers.

	// Both walks share one interval in which entity iteration is in progress.
	s_physlib_island_entity_iterator iterator;
	iterator.world = (s_physlib_world_islands *)g_physics_simulation_world;
	iterator.mode = _physlib_island_walk_active;
	iterator.visiting_inactive_islands = false;
	iterator.island_index = NONE;
	iterator.body_index = NONE;
	iterator.unused_walk_flag = 1;
	++g_physlib_entity_iteration_depth;
	while (physlib_island_entity_iterator_next(&iterator))
		++active_entities;
	iterator.world = (s_physlib_world_islands *)g_physics_simulation_world;
	iterator.mode = _physlib_island_walk_inactive;
	iterator.visiting_inactive_islands = false;
	iterator.island_index = NONE;
	iterator.body_index = NONE;
	iterator.unused_walk_flag = 1;
	while (physlib_island_entity_iterator_next(&iterator))
		++inactive_entities;
	--g_physlib_entity_iteration_depth;
	physlib_printf("Havok Performance Stats");
	physlib_printf("\t simulation islands (active/inactive):   %d/%d", active_islands, inactive_islands);
	physlib_printf("\t fixed entities:                         %d", fixed_entities);
	physlib_printf("\t dynamic entities (active/inactive):     %d/%d", active_entities, inactive_entities);

	// Debug bytes combine runtime metadata with startup and scratch debug storage.
	struct
	{
		s_physics_pool_statistics pool;
		s_physlib_fixed_pool_statistics startup;
		s_physlib_fixed_pool_statistics scratch;
		s_physlib_physical_pool_statistics physical;
	} memory;
	physlib_physical_pool_get_statistics(g_physlib_physical_pool, &memory.physical);
	physlib_scratch_pool_get_statistics(g_physlib_scratch_pool, &memory.scratch);
	physlib_runtime_pool_get_statistics(g_physlib_runtime_pool, &memory.pool);
	physlib_startup_pool_get_statistics(g_physlib_startup_pool, &memory.startup);
	// Total KB cover the 0x105470-byte block and exclude the alignment page.
	// Percent used covers only the runtime pool.
	physlib_printf("Havok Memory (total %.2f KB, debug %.2f KB, percent used %.3f)", k_physlib_memory_total_kb,
		BYTES_TO_KB(memory.pool.metadata_size + fixed_memory_debug_size(&memory.scratch) +
			fixed_memory_debug_size(&memory.startup)), memory.pool.used_fraction * 100.0f);
	physlib_printf("Startup pool: mem(%.2f KB/%.2f KB), allocs(%d)",
		BYTES_TO_KB(memory.startup.allocated_size), BYTES_TO_KB(memory.startup.total_size),
		memory.startup.allocation_count);
	// Each overflow pool prints its allocated bytes and then, as in the original, the size of its header
	// in the place where the startup pool prints its total size.
	physlib_printf("Overflow pool: mem(%.2f KB/%.2f KB), allocs(%d))",
		BYTES_TO_KB(memory.scratch.allocated_size), BYTES_TO_KB(memory.scratch.header_size),
		memory.scratch.allocation_count);
	physlib_printf("2nd Overflow pool: mem(%.2f KB/%.2f KB), allocs(%d))",
		BYTES_TO_KB(memory.physical.allocated_size), BYTES_TO_KB(memory.physical.header_size),
		memory.physical.allocation_count);
	physlib_printf("Runtime Pool(%.2f KB): usage==pages(%d/%d)*size(%.2f KB)+last(%.2f KB)",
		BYTES_TO_KB(memory.pool.allocator_size_bytes - memory.pool.metadata_size), memory.pool.used_pages,
		memory.pool.pages, BYTES_TO_KB(memory.pool.page_size), BYTES_TO_KB(memory.pool.page_size - memory.pool.free_size));
	for (long i = 0; i < memory.pool.entry_count; ++i)
	{
		s_physics_pool_statistics::s_entry *entry = &memory.pool.entries[i];
		physlib_printf("\t b%d(%d) (%d / %d (*%d))", i, entry->size, entry->used, entry->count, entry->stride);
	}

	// Find the total and maximum bytes per component in each category.
	// Count live contacts but reserved space for bodies, constraints and phantoms.
	long contacts_total = 0, bodies_total = 0, phantoms_total = 0, constraints_total = 0;
	long contacts_maximum = 0, bodies_maximum = 0, phantoms_maximum = 0, constraints_maximum = 0;
	struct
	{
		s_physlib_component *component;
		s_record_pool_iterator iterator;
	} components;
	components.iterator.data = g_physlib_components;
	components.iterator.index = NONE;
	while ((components.component = (s_physlib_component *)data_iterator_next_inlined(&components.iterator)) != NULL)
	{
		long contacts, constraints, phantoms, bodies;
		physlib_component_memory_usage_get(components.component, &contacts, &bodies, &constraints, &phantoms);
		contacts_total += contacts;
		bodies_total += bodies;
		phantoms_total += phantoms;
		constraints_total += constraints;
		if (contacts_maximum <= contacts) contacts_maximum = contacts;
		if (bodies_maximum <= bodies) bodies_maximum = bodies;
		if (phantoms_maximum <= phantoms) phantoms_maximum = phantoms;
		if (constraints_maximum <= constraints) constraints_maximum = constraints;
	}
	physlib_printf("Havok Component Meta Information Resource Stats");
	physlib_printf("HEAP meta contact point memory %.2f KB (max %d), meta rigid body memory %.2f KB (max %d)",
		BYTES_TO_KB(contacts_total), contacts_maximum, BYTES_TO_KB(bodies_total), bodies_maximum);
	physlib_printf("HEAP meta phantom memory %.2f KB (max %d), meta constaint memory %.2f KB (max %d)",
		BYTES_TO_KB(phantoms_total), phantoms_maximum, BYTES_TO_KB(constraints_total), constraints_maximum);
	physlib_printf("TOAL HEAP meta memory %.2f KB",
		BYTES_TO_KB(contacts_total + bodies_total + constraints_total + phantoms_total));
}

#undef BYTES_TO_KB
