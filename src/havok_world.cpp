// @flags /O2 /Ob1 /arch:SSE /Gr
/* HAVOK_WORLD.CPP: the physics (Havok) system's lifecycle callbacks
   (0x441624..0x441638 in the lifecycle table) */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "data_array.h"
#include "globals.h"
#include "havok_components.h"
#include "object_iterator.h"
#include "havok_reference.h"
#include "contact_shape.h"
#include "object_tag_definitions.h"
#include <xtl.h>

extern bool g_havok_cleanup_in_progress;

struct s_havok_collidable_pair
{
 byte *first_collidable;
 byte *second_collidable;
 byte field_8[8];
};
struct s_havok_island_pairs
{
 byte field_0[0x68];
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

extern hkWorld *g_physics_simulation_world;
byte *__fastcall havok_world_get_fixed_body(hkWorld *world);
long havok_entity_component_index_get(hkEntity const *entity);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);

// @retail 0x1c5690
real c_world_contact_update::evaluate(void const *body, void const *query)
{
	s_contact_body_view const *root = body ? (s_contact_body_view const *)((byte const *)body - 0x10) : NULL;
	c_world_query_filter *filter = (c_world_query_filter *)(((s_world_query_view *)g_physics_simulation_world)->filter + 8);
	byte *local_0 = havok_world_get_fixed_body(g_physics_simulation_world) + 0xc;
	if (filter->accepts(root, local_0).m_bool && root->type == 1 && root->entity)
	{
		long component_index = havok_entity_component_index_get(root->entity);
		if (component_index != NONE)
			object_set_physics_at_rest(havok_component_get(component_index)->object_index, false);
	}
	return 1.0f;
}

class c_contact_callback
{
public:
	__forceinline c_contact_callback() {}
	__forceinline c_contact_callback(bool value) : found(value) {}
	virtual ~c_contact_callback() {}
	virtual void hit(void const *query, s_contact_body_view const *body) = 0;
	bool found;
	byte unknown05[3];
	static void operator delete(void *block)
	{
		g_havok_memory_allocator->allocate((long)block, 8, 0x1a);
	}
};

class c_contact_presence : public c_contact_callback
{
public:
	virtual void hit(void const *query, s_contact_body_view const *body);
};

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

// @retail 0x1d4880
void c_contact_presence::hit(void const *query, s_contact_body_view const *body)
{
	s_contact_body_view const *root = body;
	while (root->parent)
		root = root->parent;
	if (root->type == 1 && root->entity && !contact_shape_has_material(body))
		found = true;
}

// @retail 0x1c5400
void c_contact_exclusion::hit(void const *query, s_contact_body_view const *body)
{
	s_contact_body_view const *root = body;
	while (root->parent)
		root = root->parent;
	if (root->type == 1 && root->entity)
	{
		long component_index = havok_entity_property_get(root->entity, HAVOK_PROPERTY_COMPONENT_INDEX);
		if (!contact_shape_has_material(body) && (excluded_component == NONE || excluded_component != component_index))
		{
			found = true;
			found_other = true;
		}
	}
}

bool havok_component_any_rigid_body_active(s_havok_component *component);
void havok_component_rigid_body_linear_velocity_set(long rigid_body_index, s_havok_component *component, vector3f const *velocity);
void havok_component_rigid_body_angular_velocity_set(long rigid_body_index, s_havok_component *component, vector3f const *velocity);
void havok_component_rigid_bodies_activate(s_havok_component *component);

struct s_velocity_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_havok_object *object;
};

// Sets linear or angular velocity on movable bodies and optionally wakes the component.
// @retail 0x1c4b00
void havok_object_set_velocity(long object_index, void *linear, void *angular, bool force)
{
	s_havok_object *object = havok_object_get(object_index);
	if (object->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(object->havok_component_index);
		if (force || havok_component_any_rigid_body_active(component))
		{
			if ((1 << ((s_velocity_object_header *)g_object_headers->data)[object_index & 0xffff].type) & 2)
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
					if (!body->m_fixed && body->m_motion->kind_code() != 6)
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

/* the havok components (havok_components.cpp) */
void havok_components_initialize(void);

void havok_scenery_map_allocate(void);
void impacts_initialize(void);
void havok_memory_allocate_block(void);
void havok_scratch_pool_initialize(void);
void havok_overflow_pools_dispose(void);
void impacts_dispose(void);

/* an aligned block of physical memory: the offset back to the allocation
   sits before it */
void *g_havok_memory_block;

// Initializes the physics object count, impact tables, components and memory pools.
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

PRIVATE __forceinline byte *havok_get_allocation_base(void *arg_0)
{
	byte *local_0 = (byte *)arg_0;
	return local_0 - ((long *)local_0)[-1];
}

// Frees the physics memory pools, component storage and impact tables.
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
/* the havok components (0xa0 bytes; havok_components.cpp) as the physics
   update sees them: a list of contacts at +0x70, each 0x60 bytes */
struct s_havok_contact_state
{
	byte unknown00[0xa8];
	long time;
	word flags;
};

struct s_havok_contact_owner
{
	byte unknown00[0x44];
	s_havok_contact_state *state;
};

struct s_havok_contact
{
	byte unknown00[0x40];
	s_havok_contact_owner *owner;
	byte unknown44[0x60 - 0x44];
};

/* an hkArray of contacts */
struct s_havok_contact_array
{
	s_havok_contact *data;
	long size;
	dword capacity_and_flags;

	s_havok_contact &operator[](long index)
	{
		return data[index];
	}
};

struct s_havok_component_contacts
{
	byte unknown00[0x70];
	s_havok_contact_array contacts;
	byte unknown7c[0xa0 - 0x7c];
};

inline s_havok_component_contacts *havok_component_contacts_get(long component_index)
{
	return &((s_havok_component_contacts *)g_havok_components->data)[component_index & 0xffff];
}

// @retail 0x1c3930
bool havok_object_type_can_have_component(long definition_index)
{
	byte type = *g_tag_instances[definition_index & 0xffff].bytes;
	bool result = true;

	if ((1 << type) & 0x1883)
	{
		if (!g_havok_components_enabled)
		{
			result = *g_havok_object_count < 0x200;
		}
		else
		{
			result = g_havok_components->actual_count < g_havok_components->maximum_count;
		}
	}
	return result;
}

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

// @retail 0x1c4fc0
void havok_component_contacts_mark1(long component_index)
{
	if (component_index != NONE)
	{
		s_havok_component_contacts *component = havok_component_contacts_get(component_index);
		long i;

		for (i = 0; i < component->contacts.size; i++)
		{
			s_havok_contact *contact = &component->contacts[i];
			s_havok_contact_state *state = contact->owner->state;

			if (state)
			{
				if (state->time != g_game_time_globals->game_time)
				{
					state->flags = 0;
				}
				state->flags |= 1;
				state->time = g_game_time_globals->game_time;
			}
		}
	}
}

// @retail 0x1c5040
void havok_component_contacts_mark2(long component_index)
{
	if (component_index != NONE)
	{
		s_havok_component_contacts *component = havok_component_contacts_get(component_index);
		long i;

		for (i = 0; i < component->contacts.size; i++)
		{
			s_havok_contact *contact = &component->contacts[i];
			s_havok_contact_state *state = contact->owner->state;

			if (state)
			{
				if (state->time != g_game_time_globals->game_time)
				{
					state->flags = 0;
				}
				state->flags |= 2;
				state->time = g_game_time_globals->game_time;
			}
		}
	}
}
#define PIN(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

/* the game time of the last ... (NONE when unset) */
long g_havok_objects_rebuild_time = NONE;

// Tests whether Havok rebuilt the object components this tick or within the preceding three ticks.
// @retail 0x1c58a0
bool havok_is_rebuild_recent(void)
{
	long time = g_havok_objects_rebuild_time;
	bool result = false;

	if (time != NONE)
	{
		long game_time = g_game_time_globals->game_time;

		long lower = game_time - 3;

		result = (time < lower ? lower : game_time < time ? game_time : time) == time;
	}
	return result;
}

/* a Havok collision body: its shape, the shape key in its parent, and the
   parent body */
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

// @retail 0x1c55b0
long havok_cd_body_shape_key_get(s_havok_cd_body const *body)
{
	long result = NONE;

	while (body->parent)
	{
		if (body->parent->shape->user_data == 0xcabcabb0)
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

// @retail 0x1c4560
void havok_printf(char const *format, ...)
{
	char buffer[0x104];
	va_list arguments;

	va_start(arguments, format);
	_vsnprintf(buffer, 0xfe, format, arguments);
}
void havok_component_delete(long component_index);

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
/* the physics world and its counters */
hkWorld *g_physics_simulation_world;
long g_havok_world_entity_count;

struct s_havok_body_observer_list;
extern s_havok_body_observer_list *g_havok_bsp_rigid_body;
extern void *g_havok_bsp_contact_listener;

void havok_recover_pending_islands(void);
void havok_memory_relieve_pressure(void);
long object_get_root(long object_index);
void word_flag_set(word *flags, long bit, bool value);
long havok_component_new(long object_index);
void havok_component_build_for_object(long component_index);
struct s_havok_component;
void havok_component_remove_from_world(s_havok_component *component);
void __stdcall havok_component_release_bodies(s_havok_component *component);
void havok_component_add_to_world(s_havok_component *component);

/* the object headers as the physics code reads them */
struct s_physics_object_header
{
	short identifier;
	byte flags;
	byte type;
	short cluster_index;
	byte unknown06[2];
	struct s_physics_object *object;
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
			word bit12 : 1;
			word unknownc0_13 : 3;
		};
	};
	byte unknown0c2[0x11a - 0xc2];
	short region_variants_offset;
};

/* the havok components (havok_components.cpp) as the physics code reads them */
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

/* the model's regions (the object definition's model, +0x70) */
struct s_model_permutation_view
{
	byte unknown0[6];
	char region;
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
	return &((s_physics_object_header *)g_object_headers->data)[object_index & 0xffff];
}

PRIVATE inline s_physics_object *physics_object_get(long object_index)
{
	return physics_object_header_get(object_index)->object;
}

PRIVATE inline s_havok_component_flags *havok_component_flags_get(long component_index)
{
	return &((s_havok_component_flags *)g_havok_components->data)[component_index & 0xffff];
}


// Detaches the observer and removes the BSP body from the physics world.
// @retail 0x1c29d0
void havok_bsp_remove_body(void)
{
	((c_physics_body_island_view *)g_havok_bsp_rigid_body)->entity_observer_detach((c_havok_entity_observer *)g_havok_bsp_contact_listener);
	g_havok_world_entity_count--;
	g_physics_simulation_world->entity_world_remove((hkEntity *)g_havok_bsp_rigid_body);
	havok_recover_pending_islands();
}

// Counts an eligible object in a cluster and creates its component when simulation is enabled.
// @retail 0x1c35f0
void __stdcall havok_object_attach(long object_index)
{
	s_physics_object_header *header = physics_object_header_get(object_index);

	if (((1 << header->type) & 0x1883) && !(header->flags & 0x10))
	{
		long root_index = object_get_root(object_index);
		s_physics_object_header *root = physics_object_header_get(root_index);

		word_flag_set(&header->object->flags, 0xc, false);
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
#pragma inline_depth(0)
				word_flag_set(&header->object->flags, 0xc,
					TEST_FIELD_BIT(component->has_phantom_shapes) || TEST_FIELD_BIT(component->uses_replacement_bodies));
#pragma inline_depth()
			}
			havok_object_count(object_index);
		}
	}
}

// Attaches missing components throughout the object tree, stopping at the specified parent.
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

/* sets the flags of the object's havok component and rebuilds it, with the
   component's active state handled around the change.
   Retail keeps both arguments on the stack (ret 8). With the attachment
   helper call at object_link_to_parent_node -> object_make_inactive kept out of line, the code-reference
   cycle preserves this convention without an address-escape marker. */
// @retail 0x1c3770
void __stdcall havok_object_rebuild_component(long object_index, dword flags)
{
	s_physics_object *object = physics_object_get(object_index);

	if (object->havok_component_index != NONE)
	{
		s_havok_component_flags *component = havok_component_flags_get(object->havok_component_index);
		bool active = TEST_FIELD_BIT(component->is_in_world);

		if (active)
		{
			havok_component_remove_from_world((s_havok_component *)component);
		}
		havok_component_release_bodies((s_havok_component *)component);
		component->flags = flags;
		havok_component_build_for_object(object->havok_component_index);
		if (active)
		{
			havok_component_add_to_world((s_havok_component *)component);
		}
	}
}

// Rebuilds the component with default flags on object activation unless it is exempt.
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

PRIVATE inline char model_permutation_region_get(s_model_region_view const *region, char permutation)
{
	return permutation == NONE ? NONE : region->permutations[permutation].region;
}

// Rebuilds the component if a model permutation change selects a different physics region.
// @retail 0x1c54b0
void havok_object_on_permutation_change(char const *variants, long object_index)
{
	s_physics_object *object = physics_object_get(object_index);

	if (object->havok_component_index != NONE &&
		TEST_FIELD_BIT(havok_component_flags_get(object->havok_component_index)->uses_physics_model))
	{
		s_object_definition_view *definition = (s_object_definition_view *)g_tag_instances[object->tag_index & 0xffff].bytes;
		s_model_view *model = (s_model_view *)g_tag_instances[definition->model_tag_index & 0xffff].bytes;
		char const *current = (char const *)object + object->region_variants_offset;
		long i;

		for (i = 0; i < model->region_count; i++)
		{
			s_model_region_view const *region = &model->regions[i];

			if (variants[i] == current[i])
				continue;
			if (variants[i] == NONE || current[i] == NONE)
			{
				if (region->permutations[variants[i] == NONE ? current[i] : variants[i]].region == NONE)
					continue;
			}
			else if (region->permutations[variants[i]].region == region->permutations[current[i]].region)
				continue;
			havok_object_rebuild_component(object_index, 0);
			break;
		}
	}
}


/* discards every physics island whose entities all belong to objects with bit 8 of the physics flags set */
// @retail 0x1c50c0
void havok_discard_sleeping_islands(void)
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
			g_physics_simulation_world->world_island_discard(island);
			removed = true;
		}
		island_index += !removed;
	}
}

// Recreates components for all eligible objects, discards resting islands and records the tick.
// @retail 0x1c2a10
void havok_objects_rebuild(void)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;

	object_iterator_new(&state.iterator, 0, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		physics_object_get(state.iterator.object_index)->havok_component_index = NONE;
	}
	object_iterator_new(&state.iterator, 0, 0);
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
	havok_discard_sleeping_islands();
	g_havok_objects_rebuild_time = g_game_time_globals->game_time;
}

bool havok_evict_object(long attempt, bool active, bool any_object, bool even_if_unknown, long excluded_component_index);

// Matches only while havok_evict_object keeps retail's link-time convention (see the comment above it).
// @retail 0x1c51c0
void havok_enforce_entity_limit(long component_index)
{
	bool force = false;
	long attempt = 0;

	while (g_havok_world_entity_count > 0x34e)
	{
		if (!havok_evict_object(attempt, force, false, true, component_index))
		{
			if (attempt < 2)
			{
				attempt++;
			}
			else if (!force)
			{
				force = true;
				attempt = 0;
			}
		}
	}
}

/* the object as havok_entity_get_eviction_candidate reads it */
struct s_physics_object_flags_view
{
	byte unknown000[4];
	dword unknown004_0 : 14;
	dword is_on_garbage_list : 1;
	dword unknown004_15 : 17;
	byte unknown008[0x13c - 0x8];
	long controlling_player_index;
};

/* what havok_evict_object reads at +0xb4 of g_globals_tag */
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

/* an hkArray of simulation islands */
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
	point3f position;
	byte unknown03c[0x70 - 0x3c];
	vector3f velocity;
	byte unknown07c[0xd4 - 0x7c];
	long unknownd4;
};

struct s_physics_entity_view
{
	byte unknown00[0x8c];
	long priority;
};

bool simulation_object_is_client_copy(long object_index);
#include "effect_new_from_impact.h"
void __stdcall object_request_deletion(long object_index);
void havok_object_detach(long object_index);

// Returns the object if it passes the current eviction rules and exclusions, or -1.
// @retail 0x1c3f30
long havok_entity_get_eviction_candidate(hkEntity *entity, long attempt, bool any_object, bool even_if_unknown, long excluded_component_index)
{
	long index = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	long result = NONE;

	if (index != NONE)
	{
		long component_index = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);

		if (component_index != excluded_component_index)
		{
			long object_index = havok_component_flags_get(component_index)->object_index;

			if (!simulation_object_is_client_copy(object_index) || even_if_unknown)
			{
				s_physics_object_header *header = physics_object_header_get(object_index);
				bool unknown = TEST_FIELD_BIT(((s_physics_object_flags_view *)header->object)->is_on_garbage_list);

				if (any_object || (header->flags & 1))
				{
					if (unknown)
					{
						result = object_index;
					}
					else if ((1 << header->type) & 3)
					{
						if (attempt >= 2 && ((s_physics_object_flags_view *)physics_object_get(object_index))->controlling_player_index == NONE)
						{
							result = object_index;
							goto done;
						}
					}
					else if (((1 << header->type) & 0x800) && attempt >= 1)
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
	byte field_0[3];
	bool did_evict;
	long best_priority;
	long candidate_object_index;
	s_simulation_island_array *islands;
	long island_index;
};

// Retail takes the attempt in ECX and the active flag in AL: a link-time convention, which this function gets only
// when link-time code generation finishes it before both of its callers (havok_memory_relieve_pressure and havok_enforce_entity_limit). The bottom-up
// walk does that with three callee mention orders, each marked where it stands: damage_apply_constraint_changes declared ahead of
// damage_apply_default_kill in src/damage.cpp, impact_delete ahead of havok_recover_pending_islands in src/havok_component_removal.cpp and
// havok_recover_pending_islands ahead of havok_enforce_entity_limit in src/havok_entity_insertion.cpp (the walk then runs havok_component_remove_from_world -> impact_delete ->
// ... -> damage_apply_to_object -> damage_apply_aftermath -> ... -> havok_object_on_permutation_change -> havok_object_rebuild_component -> havok_component_add_to_world -> havok_world_add_entity -> havok_recover_pending_islands -> havok_memory_relieve_pressure -> here).
// Moving any of the three, or reading the fixed island through the world local, loses this function, havok_memory_relieve_pressure
// @retail 0x1c4040
bool havok_evict_object(long attempt, bool active, bool any_object, bool even_if_unknown, long excluded_component_index)
{
	s_havok_eviction_search local_0;
	s_physics_world_view *world = (s_physics_world_view *)g_physics_simulation_world;
	local_0.islands = active ? &world->active_islands : &world->inactive_islands;
	local_0.best_priority = 0x80000000;
	local_0.candidate_object_index = NONE;
	local_0.did_evict = false;
	long i;

	if (!active)
	{
		c_havok_body_group *island = ((s_physics_world_view *)g_physics_simulation_world)->fixed_island;

		for (i = 0; i < island->m_entity_count; i++)
		{
			hkEntity *entity = island->m_entities[i];
			long priority = ((s_physics_entity_view *)entity)->priority;

			if (priority > local_0.best_priority)
			{
				long object_index = havok_entity_get_eviction_candidate(entity, attempt, any_object, even_if_unknown, excluded_component_index);

				if (object_index != NONE)
				{
					local_0.best_priority = priority;
					local_0.candidate_object_index = object_index;
				}
			}
		}
	}
	for (local_0.island_index = 0; local_0.island_index < local_0.islands->count; local_0.island_index++)
	{
		c_havok_body_group *island = local_0.islands->data[local_0.island_index];

		for (i = 0; i < island->m_entity_count; i++)
		{
			hkEntity *entity = island->m_entities[i];
			long priority = ((s_physics_entity_view *)entity)->priority;

			if (priority > local_0.best_priority)
			{
				long object_index = havok_entity_get_eviction_candidate(entity, attempt, any_object, even_if_unknown, excluded_component_index);

				if (object_index != NONE)
				{
					local_0.best_priority = priority;
					local_0.candidate_object_index = object_index;
				}
			}
		}
	}
	if (local_0.candidate_object_index != NONE)
	{
		s_physics_effect_globals *effect = ((s_tag_header_globals_physics_view *)g_globals_tag)->effect;
		s_physics_object *object;
		bool unknown;

		if (simulation_object_is_client_copy(local_0.candidate_object_index))
		{
			physics_object_get(local_0.candidate_object_index)->flags |= 0x20;
			havok_object_rebuild_component(local_0.candidate_object_index, 0);
		}
		else
		{
			object = physics_object_get(local_0.candidate_object_index);
			if (effect->effect_index != NONE)
			{
				effect_new_from_impact(&((s_physics_object_detach_view *)object)->position, &((s_physics_object_detach_view *)object)->velocity,
					g_real_math_up3d, effect->effect_index, 0, true);
			}
			object = physics_object_get(local_0.candidate_object_index);
			if (object->havok_component_index != NONE)
			{
				havok_component_remove_from_world((s_havok_component *)havok_component_flags_get(object->havok_component_index));
			}
			object->is_physics_active = false;
			unknown = TEST_FIELD_BIT(physics_object_get(local_0.candidate_object_index)->is_physics_active);
			if (unknown)
			{
				havok_memory_relieve_pressure();
			}
			havok_object_detach(local_0.candidate_object_index);
			if (unknown)
			{
				havok_recover_pending_islands();
				havok_memory_relieve_pressure();
			}
			object_request_deletion(local_0.candidate_object_index);
		}
		local_0.did_evict = true;
	}
	return local_0.did_evict;
}


void object_request_late_update(long object_index);

PRIVATE __forceinline void havok_object_release_component(long arg_0)
{
 s_havok_object *local_0 = havok_object_get(arg_0);
 if (local_0->havok_component_index != NONE)
 {
  long local_1 = local_0->havok_component_index;
  s_havok_component *local_2 = havok_component_get(local_1);
  long local_3 = local_2->object_index;
  local_2->~s_havok_component();
  record_pool_release(g_havok_components, local_1);
  s_havok_object *local_4 = havok_object_get(local_3);
  if (TEST_FIELD_BIT(local_4->havok_flag))
  {
   local_4->havok_flag = 0;
   --*g_havok_object_count;
  }
  local_0->havok_component_index = NONE;
 }
 local_0 = havok_object_get(arg_0);
 if (TEST_FIELD_BIT(local_0->havok_flag))
 {
  local_0->havok_flag = 0;
  --*g_havok_object_count;
 }
}

/* the rigid body owning a collidable (havok_trim_crowded_islands): the owner sits 0x10 bytes
   before the collidable, and retail reads the type through the owner */
PRIVATE __forceinline hkRigidBody *havok_collidable_get_body(byte *arg_0)
{
 byte *local_1 = arg_0 - 0x10;
 long local_0 = *(long *)(local_1 + 0x18);
 return local_0 == 1 ? *(hkRigidBody **)(local_1 + 0x20) : NULL;
}

// Removes one eligible object from each island with more than 24 pairs of dynamic bodies.
// @retail 0x1c4260
void havok_trim_crowded_islands()
{
 /* read through a const pointer, as retail keeps the flag store ahead of the
    island count load */
 if (g_physics_simulation_world && !*(bool const *)&g_havok_cleanup_in_progress)
 {
  g_havok_cleanup_in_progress = true;
  for (long local_0 = 0; local_0 < g_physics_simulation_world->m_island_count; ++local_0)
  {
   c_havok_body_group *local_1 = g_physics_simulation_world->m_islands[local_0];
   long local_2 = ((s_havok_island_pairs *)local_1)->pair_count;
   if (local_2 > 24)
   {
    for (long local_3 = 0; local_3 < ((s_havok_island_pairs *)local_1)->pair_count; ++local_3)
    {
     s_havok_collidable_pair *local_4 = &((s_havok_island_pairs *)local_1)->collidable_pairs[local_3];
     hkRigidBody *local_5 = havok_collidable_get_body(local_4->first_collidable);
     hkRigidBody *local_6 = havok_collidable_get_body(local_4->second_collidable);
     if (local_5->m_motion->kind_code() == 7 || local_5->m_motion->kind_code() == 6 ||
         local_6->m_motion->kind_code() == 7 || local_6->m_motion->kind_code() == 6)
      --local_2;
    }
    if (local_2 > 24)
    {
     long local_7;
     for (long local_8 = 0; local_8 < 3; ++local_8)
     {
      long local_9 = 0x80000000;
      local_7 = NONE;
      for (long local_10 = 0; local_10 < local_1->m_entity_count; ++local_10)
      {
       hkEntity *local_11 = local_1->m_entities[local_10];
       long local_12 = ((s_physics_entity_view *)local_11)->priority;
       if (local_12 > local_9)
       {
        long local_13 = havok_entity_get_eviction_candidate(local_11, local_8, true, false, NONE);
        if (local_13 != NONE)
        {
         local_9 = local_12;
         local_7 = local_13;
        }
       }
      }
      if (local_7 != NONE)
       break;
     }
     if (local_7 != NONE)
     {
      s_physics_effect_globals *local_14 = ((s_tag_header_globals_physics_view *)g_globals_tag)->effect;
      s_physics_object *local_15 = physics_object_get(local_7);
      if (local_14->effect_index != NONE)
       effect_new_from_impact(&((s_physics_object_detach_view *)local_15)->position,
        &((s_physics_object_detach_view *)local_15)->velocity, g_real_math_up3d, local_14->effect_index, 0, true);
      local_15 = physics_object_get(local_7);
      if (local_15->havok_component_index != NONE)
       havok_component_remove_from_world((s_havok_component *)havok_component_flags_get(local_15->havok_component_index));
      local_15->is_physics_active = false;
      bool local_16 = TEST_FIELD_BIT(physics_object_get(local_7)->is_physics_active);
      if (local_16)
       havok_memory_relieve_pressure();
      havok_object_release_component(local_7);
      if (local_16)
      {
       havok_recover_pending_islands();
       havok_memory_relieve_pressure();
      }
      object_request_deletion(local_7);
     }
    }
   }
  }
  g_havok_cleanup_in_progress = false;
 }
}

// Requests a late update for the object if the entity belongs to an active component.
// @retail 0x1c4a20
void havok_entity_request_late_update(hkEntity const *entity)
{
	long component_index = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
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
	virtual void slot00() = 0;
	virtual void slot01() = 0;
	virtual void slot02() = 0;
	virtual void slot03() = 0;
	virtual void slot04() = 0;
	virtual void slot05() = 0;
	virtual void slot06() = 0;
	virtual void slot07() = 0;
	virtual void slot08() = 0;
	virtual void slot09() = 0;
	virtual void slot0a() = 0;
	virtual void slot0b() = 0;
	virtual void slot0c() = 0;
	virtual void slot0d() = 0;
	virtual void slot0e() = 0;
	virtual void search(s_world_bounds_query const *query, c_world_contact_filter *filter) = 0;
};

struct s_world_bounds_view
{
	byte unknown00[0xc4];
	c_world_bounds_search *search;
};

// Searches the box and wakes objects whose bodies pass the world filter.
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
	((s_world_bounds_view *)g_physics_simulation_world)->search->search(&query, &filter);
}


class hkShape;
bool havok_shape_is_convex(hkShape const *shape);

class c_contact_shape_container
{
public:
 virtual void slot00() = 0;
 virtual void slot01() = 0;
 virtual void slot02() = 0;
 virtual void slot03() = 0;
 virtual void slot04() = 0;
 virtual void slot05() = 0;
 virtual void slot06() = 0;
 virtual void slot07() = 0;
 virtual void slot08() = 0;
 virtual void slot09() = 0;
 virtual void slot0a() = 0;
 virtual void slot0b() = 0;
 virtual void slot0c() = 0;
 virtual c_contact_shape_view *child(long key, void *buffer) = 0;
};

#include "contact_rule_filter.h"

class c_contact_rule_filter
{
public:
 virtual hkBool accepts(void const *query, s_contact_body_view const *a, s_contact_body_view const *b,
  c_contact_shape_container *container, long key);
};

/* the flag bit of a contact shape's material data; retail's dead stack byte
   is this helper's returned hkBool */
PRIVATE __forceinline hkBool contact_metadata_flag(s_shape_material const *material)
{
 hkBool result;
 result.m_bool = material->flags & 1;
 return result;
}

// @retail 0x1c32d0
hkBool c_contact_rule_filter::accepts(void const *query, s_contact_body_view const *a, s_contact_body_view const *b,
 c_contact_shape_container *container, long key)
{
 __m128 buffer[16];
 s_contact_body_view const *root = a;
 while (root->parent)
  root = root->parent;
 if ((hkEntity *)g_havok_bsp_rigid_body == root->entity)
 {
  c_contact_shape_view *shape = key != NONE ? container->child(key, buffer) : b->get_shape();
  if (shape->type() == 0x15)
   shape = *(c_contact_shape_view **)((byte *)shape + 0xc);
  if (shape->type() == 0x17)
   shape = *(c_contact_shape_view **)((byte *)shape + 0x30);
  if (shape->type() != 0x18 && havok_shape_is_convex((hkShape *)shape))
  {
   if (shape->user_data().value && PIN(shape->user_data().value, 1, 16) != shape->user_data().value)
   {
    if (contact_metadata_flag(shape->user_data().material).m_bool)
    {
     root = a;
     while (root->parent)
      root = root->parent;
     hkRigidBody *rigid_body = root->type == 1 ? (hkRigidBody *)root->entity : NULL;
     if (rigid_body && rigid_body->m_motion->kind_code() == 7)
     {
      hkBool result;
      result.m_bool = 0;
      return result;
     }
    }
   }
  }
 }
 s_contact_body_view const *root_b = b;
 while (root_b->parent)
  root_b = root_b->parent;
 long key_b = root_b->filter_key;
 root = a;
 while (root->parent)
  root = root->parent;
 return ((c_contact_rule_fallback *)((byte *)this - 0xc))->accepts(root->filter_key, key_b);
}

hkBool c_havok_bsp_collision_filter::havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *query, s_havok_filtered_shape_chain const *a,
 long b, c_havok_filtered_collection const *container, long key)
{
 pair_collection_filter *collection = this;
 return ((c_contact_rule_filter *)collection)->c_contact_rule_filter::accepts(query,
  (s_contact_body_view const *)a, (s_contact_body_view const *)b,
  (c_contact_shape_container *)container, key);
}


long havok_component_find_node_body(long object_index, long node_index);
void havok_component_rigid_body_point_impulse_apply(long index, s_havok_component *component, point3f const *point, vector3f const *change);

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

// Applies an impulse or velocity change to selected bodies and reports any change to the main body.
// @retail 0x1c4c50
bool __stdcall havok_object_apply_impulse(long object_index, long node_index, point3f const *point,
 vector3f const *change_a, vector3f const *change_b, long *result_object, vector3f *linear, vector3f *angular)
{
 s_velocity_object_header *headers = (s_velocity_object_header *)g_object_headers->data;
 s_havok_object *object = headers[object_index & 0xffff].object;
 bool result = false;
 if (object->havok_component_index != NONE)
 {
  long root_index = object_get_root(object_index);
  s_havok_object *root = headers[root_index & 0xffff].object;
  /* the two changes and the loop's rigid-body counter in one record (retail's frame: count, the
     changes, the counter, the indices); the impulse call may write the first change, so the counter
     is reloaded after it */
  struct
  {
   vector3f a;
   vector3f b;
   long i;
  } changes;
  if (change_a)
   changes.a = *change_a;
  if (change_b)
   changes.b = *change_b;
  if (root->havok_component_index != NONE)
  {
   s_havok_component *component = havok_component_get(root->havok_component_index);
   if (root_index != object_index)
   {
    s_object_definition const *definition = (s_object_definition const *)g_tag_instances[*(long *)object & 0xffff].bytes;
    if (definition->acceleration_scale > 0.001f)
    {
     s_object_definition const *root_definition = (s_object_definition const *)g_tag_instances[*(long *)root & 0xffff].bytes;
     real scale = root_definition->acceleration_scale / definition->acceleration_scale;
     if (change_a)
     {
      changes.a.i *= scale;
      changes.a.j *= scale;
      changes.a.k *= scale;
     }
     if (change_b)
     {
      changes.b.i *= scale;
      changes.b.j *= scale;
      changes.b.k *= scale;
     }
    }
   }
   if (!havok_component_any_rigid_body_active(component))
    havok_component_rigid_bodies_activate(component);
   long indices[64];
   long count;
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
   long local_1;
   local_1 = component->rigid_bodies.size;
   for (long i = 0; i < local_1; ++i)
    indices[i] = i;
   count = local_1;
selected:
   for (changes.i = 0; changes.i < count; ++changes.i)
   {
    long index = indices[changes.i];
    hkRigidBody *body = havok_component_rigid_body_get(index, component);
    if (!body->m_fixed && body->m_motion->kind_code() != 6)
    {
     if (point && change_a && !TEST_FIELD_BIT(component->is_rotation_locked))
     {
      havok_component_rigid_body_point_impulse_apply(index, component, point, &changes.a);
     }
     else if (change_a)
      component->rigid_body_linear_velocity_change(index, &changes.a);
     if (change_b && !TEST_FIELD_BIT(component->is_rotation_locked))
      component->rigid_body_linear_velocity_add(index, &changes.b);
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

class c_world_callback_registration
{
public:
    void remove(void *callback);
};

c_havok_reference_counted *g_havok_island_listener;
c_havok_reference_counted *g_havok_overlap_listener;

// Unregisters the world callback and releases the world and its overlap listener.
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

class c_contact_query_allocator
{
public:
    virtual void slot0() = 0;
    virtual void slot1() = 0;
    virtual void slot2() = 0;
    virtual void slot3() = 0;
    virtual void *allocate(long size, long kind) = 0;
};

PRIVATE __forceinline void *contact_query_allocate(long size)
{
    void *block = ((c_contact_query_allocator *)g_havok_memory_allocator)->allocate(size, 0x2c);
    ((c_havok_reference_counted *)block)->allocation_size = (word)size;
    return block;
}

struct c_contact_query_bounds_info
{
    long filter;
    void *shape;
    long unknown08;
    s_havok_array properties;
    byte unknown18[8];
    hkVector4 lower, upper;
    c_contact_query_bounds_info();
    __forceinline ~c_contact_query_bounds_info()
    {
        if (!(properties.capacity_and_flags & 0x80000000))
            g_havok_memory_allocator->allocate((long)properties.data, (properties.capacity_and_flags & 0x7fffffff) * 8, 0x12);
    }
};

struct c_contact_query_transform_info
{
    long filter;
    void *shape;
    long unknown08;
    s_havok_array properties;
    byte unknown18[8];
    hkTransform transform;
    c_contact_query_transform_info();
    ~c_contact_query_transform_info()
    {
        if (!(properties.capacity_and_flags & 0x80000000))
            g_havok_memory_allocator->allocate((long)properties.data, (properties.capacity_and_flags & 0x7fffffff) * 8, 0x12);
    }
};

class c_contact_query_bounds_volume
{
public:
    c_contact_query_bounds_volume(c_contact_query_bounds_info const *info);
    byte unknown00[0x80];
    s_contact_body_view **bodies;
    long count;
    byte unknown88[8];
    static void *operator new(size_t size) { return contact_query_allocate(size); }
};

class c_contact_query_transform_volume
{
public:
    c_contact_query_transform_volume(c_contact_query_transform_info const *info);
    virtual ~c_contact_query_transform_volume();
    byte unknown04[0xd0 - 4];
    static void *operator new(size_t size) { return contact_query_allocate(size); }
};

class c_contact_query_dispatch
{
public:
    virtual void slot00() = 0;
    virtual void slot01() = 0;
    virtual void slot02() = 0;
    virtual void slot03() = 0;
    virtual void slot04() = 0;
    virtual void slot05() = 0;
    virtual void slot06() = 0;
    virtual void slot07() = 0;
    virtual void slot08() = 0;
    virtual void slot09() = 0;
    virtual void slot0a() = 0;
    virtual void slot0b() = 0;
    virtual void query(c_contact_callback *callback) = 0;
};

class c_contact_query_world
{
public:
    void *add(void *volume);
    void remove(void *volume);
};

struct s_contact_query_object
{
    byte unknown00[0x30];
    point3f center;
    real radius;
};

extern real g_havok_contact_margin;

PRIVATE __forceinline void contact_query_center(s_contact_query_object const *object, point3f *center)
{
    *center = object->center;
}

// Wakes movable bodies inside a box around the object expanded by the collision margin.
// @retail 0x1c5710
void havok_object_wake_neighbors(long object_index)
{
    c_contact_query_bounds_info info;
    s_contact_query_object *object = (s_contact_query_object *)havok_object_get(object_index);
    point3f center;
    contact_query_center(object, &center);
    real radius = g_havok_contact_margin * 2.0f + object->radius;
    info.lower.set(center.x - radius, center.y - radius, center.z - radius);
    info.upper.set(center.x + radius, center.y + radius, center.z + radius);
    c_contact_query_bounds_volume *volume = new c_contact_query_bounds_volume(&info);
    ((c_contact_query_world *)g_physics_simulation_world)->add(volume);
    for (long i = 0; i < volume->count; ++i)
    {
        s_contact_body_view *body = volume->bodies[i];
        if (body->type == 1 && body->entity && !((hkRigidBody *)body->entity)->m_fixed)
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

// Tests a transformed shape for contact with another body while ignoring the specified component.
// @retail 0x1c5210
bool havok_shape_has_contact(transform4x3f const *matrix, void *shape, long excluded_component, long filter)
{
    (void)&shape;
    (void)&excluded_component;
    (void)&filter;
    c_contact_query_transform_info info;
    c_contact_exclusion callback;
    callback.found_other = false;
    callback.excluded_component = excluded_component;
    info.shape = shape;
    info.filter = filter;
    component_matrix_frame(matrix, &info.transform);
    c_contact_query_transform_volume *volume = new c_contact_query_transform_volume(&info);
    _control87(0x9001f, 0x8001f);
    _mm_setcsr(_mm_getcsr() | 0x1f80);
    ((c_contact_query_world *)g_physics_simulation_world)->add(volume);
    ((c_contact_query_dispatch *)volume)->query(&callback);
    bool result = callback.found_other;
    ((c_contact_query_world *)g_physics_simulation_world)->remove(volume);
    _mm_setcsr(_mm_getcsr() & 0xffffffc0);
    _clearfp();
    _control87(0x9001f, 0xfffff);
    havok_reference_remove((c_havok_reference_counted *)volume);
    return result;
}

class c_havok_abstract_allocator;
extern c_havok_abstract_allocator *g_havok_startup_pool;
extern c_havok_abstract_allocator *g_havok_runtime_pool;
extern c_havok_fixed_memory *g_havok_physical_pool;
short g_havok_entity_iteration_depth;

struct s_fixed_memory_statistics
{
    long header_size, allocated_size, unknown08, allocation_count, unknown10;
};
struct s_fixed_memory_statistics_16
{
    long header_size, allocated_size, allocation_count, debug_size;
};
struct s_physics_pool_statistics
{
    long allocated, pages, used_pages, page_size, free_size;
    real used_fraction;
    struct s_entry { long size, stride, count, used; } entries[16];
    long metadata_size, entry_count;
};
struct s_havok_world_islands;
struct s_havok_island_entity_iterator
{
    byte unknown00;
    bool second;
    byte unknown02[2];
    long group;
    long index;
    s_havok_world_islands *groups;
    long mode;
};

class c_physics_statistics_allocator
{
public:
    virtual void slot0() = 0;
    virtual void slot1() = 0;
    virtual void slot2() = 0;
    virtual void slot3() = 0;
    virtual void slot4() = 0;
    virtual void slot5() = 0;
    virtual void slot6() = 0;
    virtual void statistics(long *result) = 0;
};

bool havok_island_entity_iterator_next(s_havok_island_entity_iterator *iterator);
void fixed_memory_get_statistics(c_havok_fixed_memory *memory, s_fixed_memory_statistics *statistics);
void fixed_memory_get_statistics_16(c_havok_fixed_memory *memory, s_fixed_memory_statistics_16 *statistics);
void havok_startup_pool_get_statistics(c_havok_abstract_allocator *memory, s_fixed_memory_statistics_16 *statistics);
void havok_runtime_pool_get_statistics(c_havok_abstract_allocator *memory, s_physics_pool_statistics *statistics);
long havok_component_memory_usage_get(s_havok_component const *component, long *constraints, long *bodies, long *contacts, long *other);

/* the debug bytes of a fixed-size pool (the startup and overflow pools both report them) */
static inline long fixed_memory_debug_size(s_fixed_memory_statistics_16 const *statistics)
{
    return statistics->debug_size;
}

#define BYTES_TO_KB(bytes) ((real)(bytes) / 1024.0f)

/* dumps Havok simulation, pool and component memory statistics */
// @retail 0x1c4590 standard
void __stdcall havok_report_statistics(long flags)
{
    byte *world = (byte *)g_physics_simulation_world;
    c_physics_statistics_allocator *allocator = (c_physics_statistics_allocator *)g_havok_memory_allocator;
    long active_islands = *(long *)(world + 0xc);
    long inactive_islands = *(long *)(world + 0x18);
    long fixed_entities = *(long *)(*(byte **)(world + 0x2c) + 0x40);
    long allocator_statistics[4];
    long active_entities = 0, inactive_entities = 0;
    allocator->statistics(allocator_statistics);
    s_havok_island_entity_iterator iterator;
    iterator.groups = (s_havok_world_islands *)g_physics_simulation_world;
    iterator.mode = 0;
    iterator.second = false;
    iterator.group = NONE;
    iterator.index = NONE;
    iterator.unknown00 = 1;
    ++g_havok_entity_iteration_depth;
    while (havok_island_entity_iterator_next(&iterator))
        ++active_entities;
    iterator.groups = (s_havok_world_islands *)g_physics_simulation_world;
    iterator.mode = 1;
    iterator.second = false;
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
    havok_printf("Havok Memory (total %.2f KB, debug %.2f KB, percent used %.3f)", 1045.109375, BYTES_TO_KB(memory.pool.metadata_size + fixed_memory_debug_size(&memory.scratch) + fixed_memory_debug_size(&memory.startup)), memory.pool.used_fraction * 100.0f);
    havok_printf("Startup pool: mem(%.2f KB/%.2f KB), allocs(%d)", BYTES_TO_KB(memory.startup.allocated_size), BYTES_TO_KB(memory.startup.header_size), memory.startup.allocation_count);
    havok_printf("Overflow pool: mem(%.2f KB/%.2f KB), allocs(%d))", BYTES_TO_KB(memory.scratch.allocated_size), BYTES_TO_KB(memory.scratch.header_size), memory.scratch.allocation_count);
    havok_printf("2nd Overflow pool: mem(%.2f KB/%.2f KB), allocs(%d))", BYTES_TO_KB(memory.physical.allocated_size), BYTES_TO_KB(memory.physical.header_size), memory.physical.allocation_count);
    havok_printf("Runtime Pool(%.2f KB): usage==pages(%d/%d)*size(%.2f KB)+last(%.2f KB)", BYTES_TO_KB(memory.pool.allocated - memory.pool.metadata_size), memory.pool.used_pages, memory.pool.pages, BYTES_TO_KB(memory.pool.page_size), BYTES_TO_KB(memory.pool.page_size - memory.pool.free_size));
    for (long i = 0; i < memory.pool.entry_count; ++i)
    {
        s_physics_pool_statistics::s_entry *entry = &memory.pool.entries[i];
        havok_printf("\t b%d(%d) (%d / %d (*%d))", i, entry->size, entry->used, entry->count, entry->stride);
    }
    long contacts_total = 0, bodies_total = 0, other_total = 0, constraints_total = 0;
    long contacts_maximum = 0, bodies_maximum = 0, other_maximum = 0, constraints_maximum = 0;
    struct
    {
        s_havok_component *component;
        s_record_pool_iterator iterator;
    } components;
    components.iterator.data = g_havok_components;
    components.iterator.index = NONE;
    while ((components.component = (s_havok_component *)data_iterator_next_inlined(&components.iterator)) != NULL)
    {
        long contacts, constraints, other, bodies;
        havok_component_memory_usage_get(components.component, &contacts, &bodies, &constraints, &other);
        contacts_total += contacts;
        bodies_total += bodies;
        other_total += other;
        constraints_total += constraints;
        if (contacts_maximum <= contacts) contacts_maximum = contacts;
        if (bodies_maximum <= bodies) bodies_maximum = bodies;
        if (other_maximum <= other) other_maximum = other;
        if (constraints_maximum <= constraints) constraints_maximum = constraints;
    }
    havok_printf("Havok Component Meta Information Resource Stats");
    havok_printf("HEAP meta contact point memory %.2f KB (max %d), meta rigid body memory %.2f KB (max %d)", BYTES_TO_KB(contacts_total), contacts_maximum, BYTES_TO_KB(bodies_total), bodies_maximum);
    havok_printf("HEAP meta phantom memory %.2f KB (max %d), meta constaint memory %.2f KB (max %d)", BYTES_TO_KB(other_total), other_maximum, BYTES_TO_KB(constraints_total), constraints_maximum);
    havok_printf("TOAL HEAP meta memory %.2f KB", BYTES_TO_KB(contacts_total + bodies_total + constraints_total + other_total));
}

#undef BYTES_TO_KB
