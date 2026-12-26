// @flags /O2 /Ob1 /arch:SSE /Gr
/* The game attaches objects to the Havok world through physics components. These routines manage
   world resources, motion, contacts and island activity, make room for new bodies and report resource use.
   An island is a group of bodies that wake and sleep together.
   Start at havok_objects_rebuild for object attachment or havok_enforce_entity_limit for eviction. */

#include "havok_floating_point.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "havok_runtime_pool.h"
#include "object_datum.h"
#include "game_state_memory.h"
#include "data_array.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_contact_presence.h"
#include "object_iterator.h"
#include "havok_reference.h"
#include "contact_shape.h"
#include "object_tag_definitions.h"
#include <xtl.h>

#include "havok_memory_pools.h"
#include "game_havok_world.h"
#include "havok_world_body_access.h"
#include "object_attachment.h"
#include "record_pool.h"
#include "havok_scenery_map_setup.h"
#include "impacts.h"
#include "game_state_module_callbacks.h"
#include "havok_island_recovery.h"
#include "object_queries.h"
#include "bit_vector.h"
#include "havok_component_removal.h"
#include "havok_component_insertion.h"
#include "simulation_objects.h"
#include "object_deletion.h"
#include "object_memory_and_update.h"
#include "havok_convex_shape_test.h"
#include "havok_component_node_body.h"
#include "havok_overflow_usage.h"
#include "havok_collision_listeners.h"
#include "havok_fixed_memory.h"
#include "value_limits.h"
#include "layout_checks.h"
#include "object_lifecycle.h"
#include "tag_links.h"
#include "boundary_overlap_listener.h"
#include "havok_world_object.h"
#include "havok_transform_shape.h"
#include "havok_swept_shape.h"
#include "havok_component_body_creation.h"
#include "contact_rule_filter.h"
#include "havok_collection_agent.h"
#if GAME_BUILD
#include "game_notes.h"
#endif

// Each pair stores two sweep handles, the agent that tests the shapes and the step
// in the search for the time of first contact. NONE disables the search.
struct s_havok_collidable_pair
{
	byte *first_collidable;
	byte *second_collidable;
	void *agent;
	long search_step;
};
CHECK_SIZE(s_havok_collidable_pair, 0x10);

struct s_havok_island_pairs
{
	byte unknown00[0x68];
	s_havok_collidable_pair *collidable_pairs;
	long pair_count;
};

#include <stdio.h>
#include <stdarg.h>

class c_world_contact_filter
{
public:
	virtual ~c_world_contact_filter() {}
	virtual real evaluate(void const *body, void const *query) = 0;
};

class c_world_contact_update : public c_world_contact_filter
{
public:
	virtual real evaluate(void const *body, void const *query);
};

// @retail 0x1c2580 deleting c_world_contact_update

class c_world_query_filter
{
public:
	virtual hkBool accepts(s_contact_body_view const *body, void const *query) = 0;
};

struct s_world_query_view
{
	byte unknown00[0xd0];
	byte *filter;
};

// Wakes the object that owns a rigid body if the collision filter accepts it against
// the world's fixed body. Returns 1 to keep the full search range for the remaining bodies.
// @retail 0x1c5690
real c_world_contact_update::evaluate(void const *body, void const *ray_index)
{
	// The bounds search supplies the sweep handle inside the contact record.
	s_contact_body_view const *root = body ?
		(s_contact_body_view const *)((byte const *)body - (long)offsetof(s_contact_body_view, sweep_box_index)) : NULL;
	// The body filter follows the reference-counted base in pair_filter_base.
	c_world_query_filter *filter = (c_world_query_filter *)(
		((s_world_query_view *)g_physics_simulation_world)->filter + (long)sizeof(c_contact_rule_fallback));
	byte *fixed_collidable = havok_world_get_fixed_body(g_physics_simulation_world) + (long)offsetof(c_havok_world_object, body);
	if (filter->accepts(root, fixed_collidable).m_bool && root->type == _havok_collidable_kind_rigid_body && root->entity)
	{
		long component_index = havok_entity_component_index_get(root->entity);
		if (component_index != NONE)
			object_set_physics_at_rest(havok_component_get(component_index)->object_index, false);
	}
	return 1.0f;
}

// @retail 0x1c24f0 deleting c_contact_presence

class c_contact_exclusion : public c_contact_callback
{
public:
	__forceinline c_contact_exclusion() : c_contact_callback(false) {}
	virtual void hit(void const *query, s_contact_body_view const *body);
	bool found_other;
	byte unknown09[3];
	long excluded_component;
};

// Records whether the query hits a rigid body whose material allows contact.
// The root identifies the rigid body. The shape that was hit supplies the material.
// A contact exclusion code other than 0xff makes the query ignore that hit.
// @retail 0x1d4880
void c_contact_presence::hit(void const *query, s_contact_body_view const *body)
{
	s_contact_body_view const *root = body;
	while (root->parent)
		root = root->parent;
	if (root->type == _havok_collidable_kind_rigid_body && root->entity && !contact_shape_has_contact_exclusion(body))
		found = true;
}

// Sets both hit flags for a rigid body whose material allows contact and whose component
// is not excluded. This lets a shape test a proposed position without hitting its own
// component. NONE allows any component.
// @retail 0x1c5400
void c_contact_exclusion::hit(void const *query, s_contact_body_view const *body)
{
	s_contact_body_view const *root = body;
	while (root->parent)
		root = root->parent;
	if (root->type == _havok_collidable_kind_rigid_body && root->entity)
	{
		long component_index = havok_entity_property_get(root->entity, HAVOK_PROPERTY_COMPONENT_INDEX);
		if (!contact_shape_has_contact_exclusion(body) && (excluded_component == NONE || excluded_component != component_index))
		{
			found = true;
			found_other = true;
		}
	}
}

struct s_velocity_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_havok_object *object;
};

// Sets the linear and angular velocities of an object's movable bodies.
// A sleeping component stays unchanged unless the caller forces the change.
// Vehicles use only the main body. All objects skip fixed and keyframed bodies.
// A null pointer leaves that velocity alone. A rotation lock blocks angular changes.
// A forced change wakes the component if it belongs to the world.
// @retail 0x1c4b00
void havok_object_set_velocity(long object_index, void *linear, void *angular, bool force)
{
	s_havok_object *object = havok_object_get(object_index);
	if (object->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(object->havok_component_index);
		if (force || havok_component_any_rigid_body_active(component))
		{
			if ((1 << ((s_velocity_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].type) & k_object_vehicle_flag)
			{
				long index = havok_component_main_rigid_body_index_get(component);
				if (index != NONE && !havok_component_rigid_body_get(index, component)->m_fixed &&
					!component->rigid_body_keyframed(index))
				{
					if (linear)
						havok_component_rigid_body_linear_velocity_set(index, component, (vector3f *)linear);
					if (angular)
						havok_component_rigid_body_angular_velocity_set(index, component, (vector3f *)angular);
				}
			}
			else
			{
				for (long index = 0; index < component->rigid_bodies.size; index++)
				{
					hkRigidBody *body = havok_component_rigid_body_get(index, component);
					if (!body->m_fixed && body->m_motion->kind_code() != _havok_motion_kind_keyframed)
					{
						if (linear)
							havok_component_rigid_body_linear_velocity_set(index, component, (vector3f *)linear);
						if (angular)
							havok_component_rigid_body_angular_velocity_set(index, component, (vector3f *)angular);
					}
				}
			}
			if (force && TEST_FIELD_BIT(component->is_in_world))
				havok_component_rigid_bodies_activate(component);
		}
	}
}

/* The startup and runtime pools share a page-aligned block of virtual memory. */
void *g_havok_memory_block;

// The game reserves the object counter and the storage for components and impacts
// before the first structure begins simulation.
// @retail 0x1c25a0
void havok_allocate_simulation_resources(void)
{
	g_havok_object_count = (long *)game_state_reserve_block("havok", "havok", sizeof(long));
	*g_havok_object_count = 0;
	havok_scenery_map_allocate();
	impacts_initialize();
	havok_components_initialize();
	havok_memory_allocate_block();
	havok_scratch_pool_initialize();
}

// Returns the start of the original allocation.
// The word before the aligned block holds the byte offset back to that address.
PRIVATE __forceinline byte *havok_get_allocation_base(void *block)
{
	byte *aligned = (byte *)block;
	return aligned - ((long *)aligned)[-1];
}

// Releases the simulation's memory block, component storage and impact records.
// The overflow pools give back their borrowed memory before the main allocation is released.
// @retail 0x1c2600
void havok_release_simulation_resources(void)
{
	byte *block;

	havok_overflow_pools_dispose();
	block = havok_get_allocation_base(g_havok_memory_block);
	if (!VirtualFree(block, 0, MEM_RELEASE))
	{
		GetLastError();
	}
	g_havok_memory_block = NULL;
	data_dispose(g_havok_components);
	g_havok_components = NULL;
	impacts_dispose();
}

enum
{
	k_havok_cluster_entered_flag = 1,
	k_havok_cluster_exited_flag = 2
};

// Each rigid body in the world points to the simulation island that records cluster changes.
struct s_havok_island_cluster_state
{
	byte unknown00[0xa8];
	long cluster_change_time;
	word cluster_change_flags;
};

struct s_havok_body_island_view
{
	byte unknown00[0x44];
	s_havok_island_cluster_state *island;
};

struct s_havok_component_body_reference
{
	byte unknown00[0x40];
	s_havok_body_island_view *rigid_body;
	byte unknown44[0x60 - 0x44];
};

struct s_havok_cluster_body_array
{
	s_havok_component_body_reference *data;
	long size;
	dword capacity_and_flags;

	s_havok_component_body_reference &operator[](long index)
	{
		return data[index];
	}
};

struct s_havok_component_bodies_view
{
	byte unknown00[0x70];
	s_havok_cluster_body_array rigid_bodies;
	byte unknown7c[0xa0 - 0x7c];
};

inline s_havok_component_bodies_view *havok_component_bodies_get(long component_index)
{
	return &((s_havok_component_bodies_view *)g_havok_components->data)[component_index & k_record_pool_index_mask];
}

// Returns true if the object type passes the component limit.
// Bipeds, vehicles, machines, crates and creatures need a free slot when components are enabled.
// While components are disabled, the game limits those objects to 512. Other types always pass.
// @retail 0x1c3930
bool havok_object_type_can_have_component(long definition_index)
{
	byte type = *g_tag_instances[definition_index & k_tag_index_mask].bytes;
	bool result = true;

	if ((1 << type) & k_object_units_machines_crates_creatures_mask)
	{
		if (!g_havok_components_enabled)
		{
			result = *g_havok_object_count < (int)k_havok_component_maximum_count;
		}
		else
		{
			result = g_havok_components->actual_count < g_havok_components->maximum_count;
		}
	}
	return result;
}

// Counts the object once toward the component limit, even before it has a component.
// Its flag prevents a second count.
// @retail 0x1c3980
void havok_object_count(long object_index)
{
	s_havok_object *object = havok_object_get(object_index);

	if (!TEST_FIELD_BIT(object->havok_flag))
	{
		object->havok_flag = 1;
		(*g_havok_object_count)++;
	}
}

// Marks each of the object's islands when the cluster check activates the object.
// Bit 0 records entry. The first change on an island each tick clears the previous tick's flags.
// @retail 0x1c4fc0
void havok_component_mark_islands_cluster_entered(long component_index)
{
	if (component_index != NONE)
	{
		s_havok_component_bodies_view *component = havok_component_bodies_get(component_index);
		long i;

		for (i = 0; i < component->rigid_bodies.size; i++)
		{
			s_havok_component_body_reference *body = &component->rigid_bodies[i];
			s_havok_island_cluster_state *state = body->rigid_body->island;

			if (state)
			{
				if (state->cluster_change_time != g_game_time_globals->game_time)
				{
					state->cluster_change_flags = 0;
				}
				state->cluster_change_flags |= (long)k_havok_cluster_entered_flag;
				state->cluster_change_time = g_game_time_globals->game_time;
			}
		}
	}
}

// Marks each of the object's islands when the cluster check deactivates the object.
// An island can record both activation and deactivation in one tick.
// @retail 0x1c5040
void havok_component_mark_islands_cluster_exited(long component_index)
{
	if (component_index != NONE)
	{
		s_havok_component_bodies_view *component = havok_component_bodies_get(component_index);
		long i;

		for (i = 0; i < component->rigid_bodies.size; i++)
		{
			s_havok_component_body_reference *body = &component->rigid_bodies[i];
			s_havok_island_cluster_state *state = body->rigid_body->island;

			if (state)
			{
				if (state->cluster_change_time != g_game_time_globals->game_time)
				{
					state->cluster_change_flags = 0;
				}
				state->cluster_change_flags |= (long)k_havok_cluster_exited_flag;
				state->cluster_change_time = g_game_time_globals->game_time;
			}
		}
	}
}

/* NONE means no rebuild tick has been recorded. */
long g_havok_objects_rebuild_time = NONE;

enum { k_havok_rebuild_grace_ticks = 3 };

// Returns true on the tick of a full component rebuild and the next three ticks.
// Collision damage skips these ticks.
// @retail 0x1c58a0
bool havok_is_rebuild_recent(void)
{
	long time = g_havok_objects_rebuild_time;
	bool result = false;

	if (time != NONE)
	{
		long game_time = g_game_time_globals->game_time;

		long lower = game_time - k_havok_rebuild_grace_ticks;

		result = (time < lower ? lower : game_time < time ? game_time : time) == time;
	}
	return result;
}

struct s_havok_shape_view
{
	byte unknown00[8];
	dword user_data;
};

struct s_havok_cd_body
{
	s_havok_shape_view *shape;
	long shape_key;
	byte unknown08[4];
	s_havok_cd_body *parent;
};

// Returns the key of the child just below the nearest marked ancestor of the hit,
// or NONE if there is no such ancestor. The value 0xcabcabb0 marks the level shape and its wrapper.
// @retail 0x1c55b0
long havok_cd_body_shape_key_get(s_havok_cd_body const *body)
{
	long result = NONE;

	while (body->parent)
	{
		if (body->parent->shape->user_data == k_havok_bsp_shape_marker)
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

// The game formats the statistics into a local buffer and discards the text.
// @retail 0x1c4560
void havok_printf(char const *format, ...)
{
	char buffer[0x104];
	va_list arguments;

	va_start(arguments, format);
	_vsnprintf(buffer, 0xfe, format, arguments);
}

// Deletes the object's component if present and removes the object from the count.
// Deleting the component clears its owner's count flag. The separate test also covers
// objects counted while components were disabled.
// @retail 0x1c37f0
void havok_object_detach(long object_index)
{
	s_havok_object *object = havok_object_get(object_index);

	if (object->havok_component_index != NONE)
	{
		havok_component_delete(object->havok_component_index);
		object->havok_component_index = NONE;
	}
	object = havok_object_get(object_index);
	if (TEST_FIELD_BIT(object->havok_flag))
	{
		object->havok_flag = 0;
		(*g_havok_object_count)--;
	}
}

hkWorld *g_physics_simulation_world;
long g_havok_world_entity_count;

struct s_havok_body_observer_list;

struct s_physics_object_header
{
	short identifier;
	byte flags;
	byte type;
	short cluster_index;
	byte unknown06[2];
	struct s_physics_object *object;
};

enum
{
	_object_phantom_or_replacement_bit = 0xc,
	k_havok_object_fixed_motion_flag = 0x20
};

struct s_physics_object
{
	long tag_index;
	byte unknown004[0xc - 0x4];
	long next_object_index;
	long first_child_index;
	byte unknown014[0xb4 - 0x14];
	long havok_component_index;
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

struct s_havok_component_flags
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

struct s_object_definition_view
{
	byte unknown00[0x38];
	long model_tag_index;
};

PRIVATE inline s_physics_object_header *physics_object_header_get(long object_index)
{
	return &((s_physics_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask];
}

PRIVATE inline s_physics_object *physics_object_get(long object_index)
{
	return physics_object_header_get(object_index)->object;
}

PRIVATE inline s_havok_component_flags *havok_component_flags_get(long component_index)
{
	return &((s_havok_component_flags *)g_havok_components->data)[component_index & k_record_pool_index_mask];
}

// Removes the fixed body that represents the level's collision geometry, called the BSP.
// The BSP contact listener must detach before the level body leaves the world.
// @retail 0x1c29d0
void havok_bsp_remove_body(void)
{
	((c_physics_body_island_view *)g_havok_bsp_rigid_body)->entity_observer_detach(
		(c_havok_entity_observer *)g_havok_bsp_contact_listener);
	g_havok_world_entity_count--;
	g_physics_simulation_world->entity_world_remove((hkEntity *)g_havok_bsp_rigid_body);
	havok_recover_pending_islands();
}

// Builds a physics component for an eligible object and adds it to the world if the object's physics is active.
// The object's root must be in a cluster and the object must be clear of the deletion flag.
// The caller detaches any old component first. Eligible objects count even when component creation is disabled.
// @retail 0x1c35f0
void __stdcall havok_object_attach(long object_index)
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

			if (g_havok_components_enabled)
			{
				s_havok_component_flags *component;

				object->havok_component_index = havok_component_new(object_index);
				havok_component_build_for_object(object->havok_component_index);
				component = havok_component_flags_get(object->havok_component_index);
				if (TEST_FIELD_BIT(object->is_physics_active))
				{
					havok_component_add_to_world((s_havok_component *)component);
				}
				// Bit 12 marks phantom shapes or replacement bodies.
				// The pragmas keep this call out of line to match the original's code.
#pragma inline_depth(0)
				word_flag_set(&header->object->flags, _object_phantom_or_replacement_bit,
					TEST_FIELD_BIT(component->has_phantom_shapes) || TEST_FIELD_BIT(component->uses_replacement_bodies));
#pragma inline_depth()
			}
			havok_object_count(object_index);
		}
	}
}

// The walk attaches missing components to each object and its children. It stops following
// a child list if the list leads back to the starting parent.
// @retail 0x1c36f0
void __stdcall havok_object_attach_recursive(long parent_index, long object_index)
{
	s_physics_object *object = physics_object_get(object_index);
	long child_index = object->first_child_index;

	if (object->havok_component_index == NONE)
	{
		havok_memory_relieve_pressure();
		havok_object_attach(object_index);
		havok_recover_pending_islands();
		havok_memory_relieve_pressure();
	}
	while (child_index != NONE)
	{
		s_physics_object *child = physics_object_get(child_index);

		if (child_index == parent_index)
		{
			break;
		}
		havok_object_attach_recursive(parent_index, child_index);
		child_index = child->next_object_index;
	}
}

/* Rebuilds the component's bodies with the supplied flags while keeping its slot.
   Bodies return to the world only if the component was in it before the rebuild. */
// @retail 0x1c3770
void __stdcall havok_object_rebuild_component(long object_index, dword flags)
{
	s_physics_object *object = physics_object_get(object_index);

	if (object->havok_component_index != NONE)
	{
		s_havok_component_flags *component = havok_component_flags_get(object->havok_component_index);
		bool was_in_world = TEST_FIELD_BIT(component->is_in_world);

		if (was_in_world)
		{
			havok_component_remove_from_world((s_havok_component *)component);
		}
		havok_component_release_bodies((s_havok_component *)component);
		component->flags = flags;
		havok_component_build_for_object(object->havok_component_index);
		if (was_in_world)
		{
			havok_component_add_to_world((s_havok_component *)component);
		}
	}
}

// Activation rebuilds a component last built while its object was inactive.
// @retail 0x1c3850
void havok_object_on_activation(long object_index)
{
	s_physics_object *object = physics_object_get(object_index);

	if (object->havok_component_index != NONE &&
		!TEST_FIELD_BIT(havok_component_flags_get(object->havok_component_index)->was_active_at_build))
	{
		havok_object_rebuild_component(object_index, 0);
	}
}

PRIVATE inline char model_physics_permutation_get(s_model_region_view const *region, char permutation)
{
	return permutation == NONE ? NONE : region->permutations[permutation].physics_permutation_index;
}

// Rebuild bodies only when the model switches to a different physics permutation.
// @retail 0x1c54b0
void havok_object_on_permutation_change(char const *previous, long object_index)
{
	s_physics_object *object = physics_object_get(object_index);

	if (object->havok_component_index != NONE &&
		TEST_FIELD_BIT(havok_component_flags_get(object->havok_component_index)->uses_physics_model))
	{
		s_object_definition_view *definition = (s_object_definition_view *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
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
			havok_object_rebuild_component(object_index, 0);
			break;
		}
	}
}

/* An island moves to the inactive list when every entity belongs to an object at rest
   (physics flag bit 8). The last active island fills the vacated slot, so the loop checks it again. */
// @retail 0x1c50c0
void havok_deactivate_sleeping_islands(void)
{
	long island_index;

	for (island_index = 0; island_index < g_physics_simulation_world->m_island_count; )
	{
		c_havok_body_group *island = g_physics_simulation_world->m_islands[island_index];
		long entity_count = island->m_entity_count;
		long count = 0;
		bool removed = false;
		long i;

		for (i = 0; i < entity_count; i++)
		{
			long component_index = havok_entity_property_get(island->m_entities[i], HAVOK_PROPERTY_COMPONENT_INDEX);

			if (component_index != NONE &&
				physics_object_get(havok_component_flags_get(component_index)->object_index)->is_at_rest)
			{
				count++;
			}
		}
		if (count == entity_count)
		{
			g_physics_simulation_world->havok_world_deactivate_island(island);
			removed = true;
		}
		island_index += !removed;
	}
}

// Rebuilds the objects' physics components after the caller disposes of the old ones.
// Clears every old index before assigning new components, then puts resting islands to sleep
// and records the tick for the collision damage check.
// @retail 0x1c2a10
void havok_objects_rebuild(void)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;

	object_iterator_new(&state.iterator, k_object_iterator_all_types, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		physics_object_get(state.iterator.object_index)->havok_component_index = NONE;
	}
	object_iterator_new(&state.iterator, k_object_iterator_all_types, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		long object_index = state.iterator.object_index;

		if (physics_object_get(object_index)->havok_component_index == NONE)
		{
			havok_memory_relieve_pressure();
			havok_object_attach(object_index);
			havok_recover_pending_islands();
			havok_memory_relieve_pressure();
		}
	}
	havok_deactivate_sleeping_islands();
	g_havok_objects_rebuild_time = g_game_time_globals->game_time;
}

#define k_havok_world_entity_eviction_target 0x34e
// As a signed long this starts below every possible constraint count, including zero.
#define k_havok_initial_constraint_count 0x80000000

enum
{
	_havok_evict_garbage = 0,
	_havok_evict_crates = 1,
	_havok_evict_uncontrolled_units = 2,
	k_havok_eviction_attempts = 3
};

// Tries to evict objects until the world has 846 entities or fewer.
// Insertion calls this at 850 entities or more. The incoming component is exempt.
// The search tries fixed and inactive islands before active ones.
// The console repeats the last attempt if it finds no candidate. GAME_BUILD stops in that case
// or after 32 successful eviction calls that fail to reduce the count.
// @retail 0x1c51c0
void havok_enforce_entity_limit(long component_index)
{
	bool search_active_islands = false;
	long attempt = _havok_evict_garbage;
#if GAME_BUILD
	/* The console repeats the last attempt for ever if nothing can go. The world has room for more bodies, so here
	   they stay. A copy of another machine's object is only rebuilt. That makes no room, and its new bodies come
	   here again. */
	enum { k_rebuild_limit = 32 };
	static bool is_making_room;
	long rebuild_count = 0;

	if (is_making_room)
		return;
	is_making_room = true;
#endif

	while (g_havok_world_entity_count > k_havok_world_entity_eviction_target)
	{
#if GAME_BUILD
		long count_before = g_havok_world_entity_count;
#endif
		if (!havok_evict_object(attempt, search_active_islands, false, true, component_index))
		{
			if (attempt < _havok_evict_uncontrolled_units)
			{
				attempt++;
			}
			else if (!search_active_islands)
			{
				search_active_islands = true;
				attempt = _havok_evict_garbage;
			}
#if GAME_BUILD
			else
				break;
#endif
		}
#if GAME_BUILD
		else if (g_havok_world_entity_count >= count_before && ++rebuild_count == k_rebuild_limit)
			break;
#endif
	}
#if GAME_BUILD
	is_making_room = false;
	if (g_havok_world_entity_count > k_havok_world_entity_eviction_target)
		port_game_note("this level has more than 846 solid bodies at once, and none of them may go: they all stay");
#endif
}

struct s_physics_object_flags_view
{
	byte unknown000[4];
	dword unknown004_0 : 14;
	dword is_on_garbage_list : 1;
	dword unknown004_15 : 17;
	byte unknown008[0x13c - 0x8];
	long controlling_player_index;
};

/* The globals tag supplies the optional effect played at the center of an evicted object's bounds. */
struct s_physics_effect_globals
{
	byte unknown0[4];
	long effect_index;
};

struct s_tag_header_globals_physics_view
{
	byte unknown00[0xb4];
	s_physics_effect_globals *effect;
};

struct s_simulation_island_array
{
	c_havok_body_group **data;
	long count;
	dword capacity_and_flags;
};

struct s_physics_world_view
{
	byte unknown00[8];
	s_simulation_island_array active_islands;
	s_simulation_island_array inactive_islands;
	byte unknown20[0x2c - 0x20];
	c_havok_body_group *fixed_island;
};

struct s_physics_object_detach_view
{
	byte unknown000[0x30];
	point3f bounds_center;
	byte unknown03c[0x70 - 0x3c];
	vector3f forward;
	byte unknown07c[0xd4 - 0x7c];
	long unknownd4;
};

struct s_physics_entity_view
{
	byte unknown00[0x8c];
	long constraint_count;
};

#include "effect_new_from_impact.h"

// Returns the entity's object index if the object qualifies for eviction, or NONE otherwise.
// The excluded component is always spared. Attempt 0 allows objects on the garbage list.
// Attempt 1 also allows crates. Attempt 2 adds bipeds and vehicles with no controlling player.
// The caller can include inactive objects with any_object and client copies with include_client_copies.
// @retail 0x1c3f30
long havok_entity_get_eviction_candidate(hkEntity *entity, long attempt, bool any_object, bool include_client_copies, long excluded_component_index)
{
	long index = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	long result = NONE;

	if (index != NONE)
	{
		// The repeated property lookup matches the original's code.
		long component_index = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);

		if (component_index != excluded_component_index)
		{
			long object_index = havok_component_flags_get(component_index)->object_index;

			if (!simulation_object_is_client_copy(object_index) || include_client_copies)
			{
				s_physics_object_header *header = physics_object_header_get(object_index);
				bool on_garbage_list = TEST_FIELD_BIT(((s_physics_object_flags_view *)header->object)->is_on_garbage_list);

				if (any_object || (header->flags & k_object_header_active))
				{
					if (on_garbage_list)
					{
						result = object_index;
					}
					else if ((1 << header->type) & k_object_unit_mask)
					{
						if (attempt >= _havok_evict_uncontrolled_units && ((s_physics_object_flags_view *)physics_object_get(object_index))->controlling_player_index == NONE)
						{
							result = object_index;
							goto done;
						}
					}
					else if (((1 << header->type) & k_object_crate_flag) && attempt >= _havok_evict_crates)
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

struct s_havok_eviction_search
{
	byte unknown00[3];
	bool did_evict;
	long largest_constraint_count;
	long candidate_object_index;
	s_simulation_island_array *islands;
	long island_index;
};

// Returns true if it evicts an object or rebuilds a client copy, even if the entity count stays the same.
// Returns false if no candidate qualifies. The first eligible entity with the longest constraint list wins.
// Cleared slots count until compaction. The inactive pass starts with the fixed island.
// Client copies are rebuilt with fixed motion. Other objects lose their component and receive a deletion request.
// @retail 0x1c4040
bool havok_evict_object(long attempt, bool search_active_islands, bool any_object, bool include_client_copies, long excluded_component_index)
{
	s_havok_eviction_search search;
	s_physics_world_view *world = (s_physics_world_view *)g_physics_simulation_world;
	search.islands = search_active_islands ? &world->active_islands : &world->inactive_islands;
	search.largest_constraint_count = k_havok_initial_constraint_count;
	search.candidate_object_index = NONE;
	search.did_evict = false;
	long i;

	// The inactive search starts with bodies fixed in place.
	if (!search_active_islands)
	{
		// Reading the fixed island through the global matches the original's code.
		c_havok_body_group *island = ((s_physics_world_view *)g_physics_simulation_world)->fixed_island;

		for (i = 0; i < island->m_entity_count; i++)
		{
			hkEntity *entity = island->m_entities[i];
			long constraint_count = ((s_physics_entity_view *)entity)->constraint_count;

			if (constraint_count > search.largest_constraint_count)
			{
				long object_index = havok_entity_get_eviction_candidate(
					entity, attempt, any_object, include_client_copies, excluded_component_index);

				if (object_index != NONE)
				{
					search.largest_constraint_count = constraint_count;
					search.candidate_object_index = object_index;
				}
			}
		}
	}
	// Only a longer constraint list can displace the current candidate.
	for (search.island_index = 0; search.island_index < search.islands->count; search.island_index++)
	{
		c_havok_body_group *island = search.islands->data[search.island_index];

		for (i = 0; i < island->m_entity_count; i++)
		{
			hkEntity *entity = island->m_entities[i];
			long constraint_count = ((s_physics_entity_view *)entity)->constraint_count;

			if (constraint_count > search.largest_constraint_count)
			{
				long object_index = havok_entity_get_eviction_candidate(
					entity, attempt, any_object, include_client_copies, excluded_component_index);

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
		s_physics_effect_globals *effect = ((s_tag_header_globals_physics_view *)g_globals_tag)->effect;
		s_physics_object *object;
		bool still_active;

		// Client copies become fixed in place.
		if (simulation_object_is_client_copy(search.candidate_object_index))
		{
			physics_object_get(search.candidate_object_index)->flags |= (long)k_havok_object_fixed_motion_flag;
			havok_object_rebuild_component(search.candidate_object_index, 0);
		}
		else
		{
			// An impact effect can mark the object's last position.
			object = physics_object_get(search.candidate_object_index);
			if (effect->effect_index != NONE)
			{
				effect_new_from_impact(&((s_physics_object_detach_view *)object)->bounds_center,
					&((s_physics_object_detach_view *)object)->forward,
					g_real_math_up3d, effect->effect_index, 0, true);
			}
			object = physics_object_get(search.candidate_object_index);
			if (object->havok_component_index != NONE)
			{
				havok_component_remove_from_world((s_havok_component *)havok_component_flags_get(object->havok_component_index));
			}
			object->is_physics_active = false;
			// The second read after clearing the flag matches the original's code.
			still_active = TEST_FIELD_BIT(physics_object_get(search.candidate_object_index)->is_physics_active);
			if (still_active)
			{
				havok_memory_relieve_pressure();
			}
			havok_object_detach(search.candidate_object_index);
			if (still_active)
			{
				havok_recover_pending_islands();
				havok_memory_relieve_pressure();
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
PRIVATE __forceinline void havok_object_release_component(long target_index)
{
	s_havok_object *target = havok_object_get(target_index);
	if (target->havok_component_index != NONE)
	{
		long component_index = target->havok_component_index;
		s_havok_component *component = havok_component_get(component_index);
		long owner_index = component->object_index;
		component->~s_havok_component();
		record_pool_release(g_havok_components, component_index);
		s_havok_object *owner = havok_object_get(owner_index);
		if (TEST_FIELD_BIT(owner->havok_flag))
		{
			owner->havok_flag = 0;
			--*g_havok_object_count;
		}
		target->havok_component_index = NONE;
	}
	target = havok_object_get(target_index);
	if (TEST_FIELD_BIT(target->havok_flag))
	{
		target->havok_flag = 0;
		--*g_havok_object_count;
	}
}

/* Returns the rigid body that owns the collision record, or null for other kinds of owners.
   An island pair points 0x10 bytes into the record. Type 1 identifies a rigid body. */
PRIVATE __forceinline hkRigidBody *havok_collidable_get_body(byte *collidable)
{
	s_contact_body_view *owner = (s_contact_body_view *)(collidable - (long)offsetof(s_contact_body_view, sweep_box_index));
	long owner_kind = owner->type;
	return owner_kind == _havok_collidable_kind_rigid_body ? (hkRigidBody *)owner->entity : NULL;
}

enum { k_dynamic_pair_limit = 24 };

// Removes at most one eligible object from each active island with more than 24 pairs
// of dynamic bodies per pass. The first attempt with a candidate wins. Client copies are exempt.
// @retail 0x1c4260
void havok_trim_crowded_islands()
{
	/* The const read keeps the flag store before the island count load to match the original's code. */
	if (g_physics_simulation_world && !*(bool const *)&g_havok_cleanup_in_progress)
	{
		g_havok_cleanup_in_progress = true;
		for (long island_index = 0; island_index < g_physics_simulation_world->m_island_count; ++island_index)
		{
			c_havok_body_group *island = g_physics_simulation_world->m_islands[island_index];

			long dynamic_pairs = ((s_havok_island_pairs *)island)->pair_count;
			if (dynamic_pairs > (int)k_dynamic_pair_limit)
			{
				for (long pair_index = 0; pair_index < ((s_havok_island_pairs *)island)->pair_count; ++pair_index)
				{
					s_havok_collidable_pair *pair = &((s_havok_island_pairs *)island)->collidable_pairs[pair_index];
					hkRigidBody *first_body = havok_collidable_get_body(pair->first_collidable);
					hkRigidBody *second_body = havok_collidable_get_body(pair->second_collidable);
					// A fixed (7) or keyframed (6) body on either side excludes the pair from the count.
					if (first_body->m_motion->kind_code() == _havok_motion_kind_fixed || first_body->m_motion->kind_code() == _havok_motion_kind_keyframed ||
						second_body->m_motion->kind_code() == _havok_motion_kind_fixed || second_body->m_motion->kind_code() == _havok_motion_kind_keyframed)
						--dynamic_pairs;
				}
				if (dynamic_pairs > (int)k_dynamic_pair_limit)
				{
					// Each attempt keeps the eligible body with the longest constraint list.
					long selected_index;
					for (long attempt = _havok_evict_garbage; attempt < k_havok_eviction_attempts; ++attempt)
					{
						long largest_constraint_count = k_havok_initial_constraint_count;
						selected_index = NONE;
						for (long entity_index = 0; entity_index < island->m_entity_count; ++entity_index)
						{
							hkEntity *entity = island->m_entities[entity_index];
							long constraint_count = ((s_physics_entity_view *)entity)->constraint_count;
							if (constraint_count > largest_constraint_count)
							{
								long candidate_index = havok_entity_get_eviction_candidate(entity, attempt, true, false, NONE);
								if (candidate_index != NONE)
								{
									largest_constraint_count = constraint_count;
									selected_index = candidate_index;
								}
							}
						}
						if (selected_index != NONE)
							break;
					}

					// The selected object leaves physics before the game requests its deletion.
					if (selected_index != NONE)
					{
						s_physics_effect_globals *effects = ((s_tag_header_globals_physics_view *)g_globals_tag)->effect;
						s_physics_object *owner = physics_object_get(selected_index);
						if (effects->effect_index != NONE)
							effect_new_from_impact(&((s_physics_object_detach_view *)owner)->bounds_center,
								&((s_physics_object_detach_view *)owner)->forward, g_real_math_up3d, effects->effect_index, 0, true);
						owner = physics_object_get(selected_index);
						if (owner->havok_component_index != NONE)
							havok_component_remove_from_world((s_havok_component *)havok_component_flags_get(owner->havok_component_index));
						owner->is_physics_active = false;
						// The second read after clearing the flag matches the original's code.
						bool still_active = TEST_FIELD_BIT(physics_object_get(selected_index)->is_physics_active);
						if (still_active)
							havok_memory_relieve_pressure();
						havok_object_release_component(selected_index);
						if (still_active)
						{
							havok_recover_pending_islands();
							havok_memory_relieve_pressure();
						}
						object_request_deletion(selected_index);
					}
				}
			}
		}
		g_havok_cleanup_in_progress = false;
	}
}

// Requests a late update for the object if its component belongs to the world.
// The console assumes the entity still has a component.
// @retail 0x1c4a20
void havok_entity_request_late_update(hkEntity const *entity)
{
	long component_index = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
#if GAME_BUILD
	// Memory cleanup can remove a sleeping body's component before this step's late updates.
	// The console passes NONE to havok_component_get, which masks it to slot 0xffff.
	if (component_index == NONE)
		return;
#endif
	s_havok_component *component = havok_component_get(component_index);
	if (TEST_FIELD_BIT(component->is_in_world))
		object_request_late_update(component->object_index);
}

struct s_world_bounds_query
{
	hkVector4 lower;
	hkVector4 upper;
	hkVector4 half_extent;
	long flags;
};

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
	virtual void search(s_world_bounds_query const *query, c_world_contact_filter *filter) = 0;
};

struct s_world_bounds_search_view
{
	byte unknown00[0xc4];
	c_world_bounds_search *search;
};

// Wakes nearby objects by sweeping a box between the two corners of a broken surface's bounds.
// The bounds hold a minimum and maximum for X, then Y, then Z.
// @retail 0x1c55e0
void havok_wake_objects_in_bounds(real const *bounds)
{
	s_world_bounds_query query;
	query.lower.set(bounds[0], bounds[2], bounds[4]);
	query.upper.set(bounds[1], bounds[3], bounds[5]);
	query.flags = 0;
	__m128 half = _mm_set_ss(0.5f);
	query.half_extent.m_quad = _mm_mul_ps(_mm_shuffle_ps(half, half, 0), _mm_sub_ps(query.upper.m_quad, query.lower.m_quad));
	c_world_contact_update filter;
	((s_world_bounds_search_view *)g_physics_simulation_world)->search->search(&query, &filter);
}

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

class c_contact_rule_filter
{
public:
	virtual hkBool accepts(void const *query, s_contact_body_view const *first_body, s_contact_body_view const *second_body,
		c_contact_shape_container *container, long key);
};

enum { k_havok_material_excludes_bsp_flag = 1 };

/* Returns true if the material excludes contact with the level's fixed body.
   Returning the material flag in a separate record matches the original's code. */
PRIVATE __forceinline hkBool contact_metadata_flag(s_shape_material const *material)
{
	hkBool result;
	result.m_bool = material->flags & k_havok_material_excludes_bsp_flag;
	return result;
}

// Decides whether the first body can collide with the selected shape of the second body.
// A key of NONE selects the second body's own shape. A material flag can exclude a convex shape
// from contact with the fixed BSP body. Otherwise the two root bodies' collision group keys decide.
// @retail 0x1c32d0
hkBool c_contact_rule_filter::accepts(void const *query, s_contact_body_view const *first_body, s_contact_body_view const *second_body,
	c_contact_shape_container *container, long key)
{
	// A collection can build the selected child in this temporary buffer.
	__m128 buffer[k_havok_collection_child_buffer_vectors];
	s_contact_body_view const *root = first_body;
	while (root->parent)
		root = root->parent;
	if ((hkEntity *)g_havok_bsp_rigid_body == root->entity)
	{
		c_contact_shape_view *shape = key != NONE ? container->child(key, buffer) : second_body->get_shape();
		// The transform and swept shape store different child pointer types.
		// Both children expose the common shape fields used by the material test.
		if (shape->type() == _havok_shape_type_transform)
			shape = (c_contact_shape_view *)((c_havok_transform_shape *)shape)->child;
		if (shape->type() == _havok_shape_type_convex_sweep)
			shape = (c_contact_shape_view *)((c_havok_swept_shape *)shape)->child;
		// Level shapes (0x18) store surface data. Values 0 through 16 also carry no material pointer.
		if (shape->type() != _havok_shape_type_surface && havok_shape_is_convex((hkShape *)shape))
		{
			if (shape->user_data().value && PIN(shape->user_data().value, c_contact_shape_view::k_shape_user_data_minimum_number,
				c_contact_shape_view::k_shape_user_data_maximum_number) != shape->user_data().value)
			{
				if (contact_metadata_flag(shape->user_data().material).m_bool)
				{
					root = first_body;
					while (root->parent)
						root = root->parent;
					hkRigidBody *rigid_body = root->type == _havok_collidable_kind_rigid_body ? (hkRigidBody *)root->entity : NULL;
					if (rigid_body && rigid_body->m_motion->kind_code() == _havok_motion_kind_fixed)
					{
						hkBool result;
						result.m_bool = 0;
						return result;
					}
				}
			}
		}
	}
	s_contact_body_view const *root_b = second_body;
	while (root_b->parent)
		root_b = root_b->parent;
	long key_b = root_b->filter_key;
	root = first_body;
	while (root->parent)
		root = root->parent;
	// This collection filter follows the reference-counted base and the body filter.
	return ((c_contact_rule_fallback *)((byte *)this -
		(long)(sizeof(c_contact_rule_fallback) + sizeof(pair_object_filter))))->accepts(root->filter_key, key_b);
}

hkBool c_havok_bsp_collision_filter::havok_mask_filter_test_child(
	s_havok_shape_kind_flags const *const *query, s_havok_filtered_shape_chain const *first_body,
	long second_body_address, c_havok_filtered_collection const *container, long key)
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

PRIVATE inline void contact_motion_vector(vector3f *out, hkVector4 const *value)
{
	contact_vector_set(out, (*value)(0), (*value)(1), (*value)(2));
}

#define k_havok_minimum_acceleration_scale 0.001f

// Applies a hit to the root object's bodies and returns true only if the hit reaches the movable main body.
// On success it supplies the owner and both velocities. Other bodies can change even when it returns false.
// Fixed and keyframed bodies are skipped. Rotation lock suppresses spin.
// Both objects need components. A node on the root can select one body.
// @retail 0x1c4c50
bool __stdcall havok_object_apply_impulse(long object_index, long node_index, point3f const *point,
	vector3f const *velocity_change, vector3f const *spin,
	long *result_object, vector3f *linear, vector3f *angular)
{
	s_velocity_object_header *headers = (s_velocity_object_header *)g_object_headers->data;
	s_havok_object *object = headers[object_index & k_object_pool_index_mask].object;
	bool result = false;
	if (object->havok_component_index != NONE)
	{
		long root_index = object_get_root(object_index);
		s_havok_object *root = headers[root_index & k_object_pool_index_mask].object;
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
		if (root->havok_component_index != NONE)
		{
			s_havok_component *component = havok_component_get(root->havok_component_index);
			if (root_index != object_index)
			{
				// For an attached object, both changes use the root's acceleration scale divided by the
				// object's scale. A scale of 0.001 or less on the object leaves the changes alone.
				s_object_definition const *definition =
					(s_object_definition const *)g_tag_instances[((s_object_common_datum *)object)->definition_index & k_tag_index_mask].bytes;
				if (definition->acceleration_scale > k_havok_minimum_acceleration_scale)
				{
					s_object_definition const *root_definition =
						(s_object_definition const *)g_tag_instances[((s_object_common_datum *)root)->definition_index & k_tag_index_mask].bytes;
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

			// The hit wakes a sleeping group of bodies.
			if (!havok_component_any_rigid_body_active(component))
				havok_component_rigid_bodies_activate(component);
			long indices[k_maximum_model_rigid_bodies];
			long count;

			// A node can limit the hit to one body.
			if (node_index != NONE && root_index == object_index)
			{
				long index = havok_component_find_node_body(root_index, node_index);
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
				hkRigidBody *body = havok_component_rigid_body_get(index, component);
				if (!body->m_fixed && body->m_motion->kind_code() != _havok_motion_kind_keyframed)
				{
					// An off-center push can also turn the body.
					if (point && velocity_change && !TEST_FIELD_BIT(component->is_rotation_locked))
					{
						havok_component_rigid_body_point_impulse_apply(index, component, point, &changes.velocity_change);
					}
					else if (velocity_change)
						component->rigid_body_linear_velocity_change(index, &changes.velocity_change);
					// Rotation lock also suppresses the torque from spin.
					if (spin && !TEST_FIELD_BIT(component->is_rotation_locked))
						component->rigid_body_torque_add(index, &changes.spin);
					// The main body supplies both velocities after the hit.
					if (havok_component_main_rigid_body_index_get(component) == index)
					{
						*result_object = component->object_index;
						body = havok_component_rigid_body_get(index, component);
						if (!body->m_fixed)
							contact_motion_vector(linear, &body->m_motion->m_linear_velocity);
						else
							*linear = *g_real_math_zero_vector3d;
						body = havok_component_rigid_body_get(index, component);
						if (!body->m_fixed)
							contact_motion_vector(angular, &body->m_motion->m_angular_velocity);
						else
							*angular = *g_real_math_zero_vector3d;
						result = true;
					}
				}
			}
		}
	}
	return result;
}

c_havok_reference_counted *g_havok_island_listener;
c_havok_reference_counted *g_havok_overlap_listener;

// Releases the game's physics world and its island and overlap listeners.
// The island listener leaves first. The overlap listener keeps a reference until it receives
// the world destruction event, so the game drops its own reference last.
// @retail 0x1c34a0
void havok_world_dispose(void)
{
	if (g_havok_island_listener)
	{
		((c_world_callback_registration *)g_physics_simulation_world)->remove(g_havok_island_listener);
		delete g_havok_island_listener;
		g_havok_island_listener = NULL;
	}
	havok_reference_remove((c_havok_reference_counted *)g_physics_simulation_world);
	g_physics_simulation_world = NULL;
	havok_reference_remove(g_havok_overlap_listener);
	g_havok_overlap_listener = NULL;
}

#include <float.h>

#include "havok_query_volume_access.h"
#include "havok_world_query_bounds.h"

// This view of c_contact_query_transform_info leaves inlining of the destructor to the compiler to match
// the original's code.
#define c_contact_query_world_transform_info_view c_contact_query_transform_info
struct c_contact_query_world_transform_info_view
{
	long collision_filter;
	void *collision_shape;
	byte broadphase_type;
	byte pad09[3];
	s_havok_array properties;
	byte unknown18[8];
	hkTransform transform;
	c_contact_query_world_transform_info_view();
	~c_contact_query_world_transform_info_view()
	{
		if (!(properties.capacity_and_flags & k_havok_array_unowned_flag))
			g_havok_memory_allocator->release_block((long)properties.data,
				(properties.capacity_and_flags & k_havok_array_capacity_mask) * (long)sizeof(s_havok_description_property),
				k_havok_array_block_tag);
	}
};
#undef c_contact_query_world_transform_info_view

// This view of c_contact_query_transform_volume omits the base and the list of bodies to match the original's code.
#define c_contact_query_transform_volume_storage_view c_contact_query_transform_volume
class c_contact_query_transform_volume_storage_view
{
public:
	c_contact_query_transform_volume_storage_view(c_contact_query_transform_info const *info);
	virtual ~c_contact_query_transform_volume_storage_view();
	byte unknown04[0xd0 - 4];
	static void *operator new(size_t size) { return contact_query_allocate(size); }
};
#undef c_contact_query_transform_volume_storage_view

struct s_contact_query_object
{
	byte unknown00[0x30];
	point3f center;
	real radius;
};

PRIVATE __forceinline void contact_query_center(s_contact_query_object const *object, point3f *center)
{
	*center = object->center;
}

// Wake each movable body overlapping a temporary box around the object. The box extends
// two contact margins beyond the object's radius in each direction.
// @retail 0x1c5710
void havok_object_wake_neighbors(long object_index)
{
	c_contact_query_bounds_info info;
	s_contact_query_object *object = (s_contact_query_object *)havok_object_get(object_index);
	point3f center;
	contact_query_center(object, &center);
	real radius = g_havok_contact_margin * 2.0f + object->radius;
	info.minimum.set(center.x - radius, center.y - radius, center.z - radius);
	info.maximum.set(center.x + radius, center.y + radius, center.z + radius);
	c_contact_query_bounds_volume *volume = new c_contact_query_bounds_volume(&info);
	((c_contact_query_world *)g_physics_simulation_world)->add(volume);
	for (long i = 0; i < volume->overlapping_bodies.size; ++i)
	{
		s_contact_body_view *body = volume->overlapping_bodies.data[i];
		if (body->type == _havok_collidable_kind_rigid_body && body->entity && !((hkRigidBody *)body->entity)->m_fixed)
			((hkRigidBody *)body->entity)->activate();
	}
	((c_contact_query_world *)g_physics_simulation_world)->remove(volume);
	havok_reference_remove((c_havok_reference_counted *)volume);
}

static inline void havok_from_vector3d(hkVector4 *havok, vector3f const *vector)
{
	havok->set(vector->i, vector->j, vector->k);
}

static inline void component_matrix_frame(transform4x3f const *matrix, hkTransform *frame)
{
	havok_from_vector3d(&frame->m_rotation.m_col0, &matrix->forward);
	havok_from_vector3d(&frame->m_rotation.m_col1, &matrix->left);
	havok_from_vector3d(&frame->m_rotation.m_col2, &matrix->up);
	hkVector4 position;
	havok_from_vector3d(&position, (vector3f const *)&matrix->position);
	frame->m_translation = position;
}

// Returns true if the shape touches an eligible rigid body at the proposed position and orientation.
// The query ignores the excluded component and shapes whose materials carry a contact exclusion code.
// NONE excludes no component.
// @retail 0x1c5210
bool havok_shape_has_contact(transform4x3f const *matrix, void *shape, long excluded_component, long filter)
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
	// The query masks floating-point exceptions and clears the status flags after removing the volume.
	_control87(k_fpu_default_control, k_fpu_exception_mask);
	_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
	((c_contact_query_world *)g_physics_simulation_world)->add(volume);
	((c_contact_query_dispatch *)volume)->query_penetrations(&callback);
	bool result = callback.found_other;
	((c_contact_query_world *)g_physics_simulation_world)->remove(volume);
	_mm_setcsr(_mm_getcsr() & k_sse_clear_exception_flags_mask);
	_clearfp();
	_control87(k_fpu_default_control, k_fpu_all_control_mask);
	havok_reference_remove((c_havok_reference_counted *)volume);
	return result;
}

short g_havok_entity_iteration_depth;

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

/* Both the startup pool and the first overflow pool report their debug storage in bytes. */
static inline long fixed_memory_debug_size(s_fixed_memory_statistics_16 const *statistics)
{
	return statistics->debug_size;
}

#define BYTES_TO_KB(bytes) ((real)(bytes) / 1024.0f)

/* The report counts active, inactive and fixed entities separately. For each kind of component
   storage it gives the total in kilobytes and the largest amount used by one component in bytes.
   The game formats each line through havok_printf without displaying it. */
// @retail 0x1c4590 standard
void __stdcall havok_report_statistics(long flags)
{
	s_physics_world_view *world = (s_physics_world_view *)g_physics_simulation_world;
	c_physics_statistics_allocator *allocator = (c_physics_statistics_allocator *)g_havok_memory_allocator;
	long active_islands = world->active_islands.count;
	long inactive_islands = world->inactive_islands.count;
	long fixed_entities = world->fixed_island->m_entity_count;
	long allocator_statistics[4];
	long active_entities = 0, inactive_entities = 0;
	allocator->statistics(allocator_statistics);

	// Both walks share one interval in which entity iteration is in progress.
	s_havok_island_entity_iterator iterator;
	iterator.groups = (s_havok_world_islands *)g_physics_simulation_world;
	iterator.mode = _havok_island_walk_active;
	iterator.visiting_inactive_islands = false;
	iterator.group = NONE;
	iterator.index = NONE;
	iterator.unknown00 = 1;
	++g_havok_entity_iteration_depth;
	while (havok_island_entity_iterator_next(&iterator))
		++active_entities;
	iterator.groups = (s_havok_world_islands *)g_physics_simulation_world;
	iterator.mode = _havok_island_walk_inactive;
	iterator.visiting_inactive_islands = false;
	iterator.group = NONE;
	iterator.index = NONE;
	iterator.unknown00 = 1;
	while (havok_island_entity_iterator_next(&iterator))
		++inactive_entities;
	--g_havok_entity_iteration_depth;
	havok_printf("Havok Performance Stats");
	havok_printf("\t simulation islands (active/inactive):   %d/%d", active_islands, inactive_islands);
	havok_printf("\t fixed entities:                         %d", fixed_entities);
	havok_printf("\t dynamic entities (active/inactive):     %d/%d", active_entities, inactive_entities);

	// The four pools report their allocations and overhead separately.
	struct
	{
		s_physics_pool_statistics pool;
		s_fixed_memory_statistics_16 startup;
		s_fixed_memory_statistics_16 scratch;
		s_fixed_memory_statistics physical;
	} memory;
	fixed_memory_get_statistics(g_havok_physical_pool, &memory.physical);
	fixed_memory_get_statistics_16(g_havok_scratch_pool, &memory.scratch);
	havok_runtime_pool_get_statistics(g_havok_runtime_pool, &memory.pool);
	havok_startup_pool_get_statistics(g_havok_startup_pool, &memory.startup);
	// The total is the 0x105470-byte allocation in KB. The percentage covers only the runtime pool.
	havok_printf("Havok Memory (total %.2f KB, debug %.2f KB, percent used %.3f)", 1045.109375,
		BYTES_TO_KB(memory.pool.metadata_size + fixed_memory_debug_size(&memory.scratch) +
			fixed_memory_debug_size(&memory.startup)), memory.pool.used_fraction * 100.0f);
	havok_printf("Startup pool: mem(%.2f KB/%.2f KB), allocs(%d)",
		BYTES_TO_KB(memory.startup.allocated_size), BYTES_TO_KB(memory.startup.total_size),
		memory.startup.allocation_count);
	// As in the original, the overflow totals include only the allocator headers.
	havok_printf("Overflow pool: mem(%.2f KB/%.2f KB), allocs(%d))",
		BYTES_TO_KB(memory.scratch.allocated_size), BYTES_TO_KB(memory.scratch.header_size),
		memory.scratch.allocation_count);
	havok_printf("2nd Overflow pool: mem(%.2f KB/%.2f KB), allocs(%d))",
		BYTES_TO_KB(memory.physical.allocated_size), BYTES_TO_KB(memory.physical.header_size),
		memory.physical.allocation_count);
	havok_printf("Runtime Pool(%.2f KB): usage==pages(%d/%d)*size(%.2f KB)+last(%.2f KB)",
		BYTES_TO_KB(memory.pool.allocator_size_bytes - memory.pool.metadata_size), memory.pool.used_pages,
		memory.pool.pages, BYTES_TO_KB(memory.pool.page_size), BYTES_TO_KB(memory.pool.page_size - memory.pool.free_size));
	for (long i = 0; i < memory.pool.entry_count; ++i)
	{
		s_physics_pool_statistics::s_entry *entry = &memory.pool.entries[i];
		havok_printf("\t b%d(%d) (%d / %d (*%d))", i, entry->size, entry->used, entry->count, entry->stride);
	}

	// One pass over the components gives the totals and the largest individual allocations.
	long contacts_total = 0, bodies_total = 0, phantoms_total = 0, constraints_total = 0;
	long contacts_maximum = 0, bodies_maximum = 0, phantoms_maximum = 0, constraints_maximum = 0;
	struct
	{
		s_havok_component *component;
		s_record_pool_iterator iterator;
	} components;
	components.iterator.data = g_havok_components;
	components.iterator.index = NONE;
	while ((components.component = (s_havok_component *)data_iterator_next_inlined(&components.iterator)) != NULL)
	{
		long contacts, constraints, phantoms, bodies;
		havok_component_memory_usage_get(components.component, &contacts, &bodies, &constraints, &phantoms);
		contacts_total += contacts;
		bodies_total += bodies;
		phantoms_total += phantoms;
		constraints_total += constraints;
		if (contacts_maximum <= contacts) contacts_maximum = contacts;
		if (bodies_maximum <= bodies) bodies_maximum = bodies;
		if (phantoms_maximum <= phantoms) phantoms_maximum = phantoms;
		if (constraints_maximum <= constraints) constraints_maximum = constraints;
	}
	havok_printf("Havok Component Meta Information Resource Stats");
	havok_printf("HEAP meta contact point memory %.2f KB (max %d), meta rigid body memory %.2f KB (max %d)",
		BYTES_TO_KB(contacts_total), contacts_maximum, BYTES_TO_KB(bodies_total), bodies_maximum);
	havok_printf("HEAP meta phantom memory %.2f KB (max %d), meta constaint memory %.2f KB (max %d)",
		BYTES_TO_KB(phantoms_total), phantoms_maximum, BYTES_TO_KB(constraints_total), constraints_maximum);
	havok_printf("TOAL HEAP meta memory %.2f KB",
		BYTES_TO_KB(contacts_total + bodies_total + constraints_total + phantoms_total));
}

#undef BYTES_TO_KB
