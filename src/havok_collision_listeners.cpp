// @flags /O2 /Gr /arch:SSE
#include "base_definitions.h"
#include "globals.h"
#include "boundary_overlap_listener.h"
#include "havok_sized_reference.h"
#include "havok_components.h"
#include "object_list.h"
#include "slot_handler.h"
#include <xmmintrin.h>
#include <math.h>

/* Interfaces whose destructors restore their retail virtual tables. */
struct s_havok_overlap_removal_event;
struct s_havok_overlap_body;
struct s_havok_island_collision_view;
class c_havok_world_listener_list
{
public:
	void detach(void *callback);
};
class c_havok_entity_activity_listener
{
public:
	virtual ~c_havok_entity_activity_listener();
	virtual void slot1(hkEntity *entity) = 0;
	virtual void slot2(hkEntity *entity) = 0;
};

class c_havok_island_listener
{
public:
	virtual ~c_havok_island_listener();
	virtual void slot1(s_havok_island_collision_view *group);
	virtual void slot2(s_havok_island_collision_view *group);
};

// Receives paired notifications when a rigid body changes activity.
// @retail 0x2777d0 deleting
c_havok_entity_activity_listener::~c_havok_entity_activity_listener()
{
}

// Creates collision agents and releases those for pairs with a fixed body as island activity changes.
// @retail 0x277800 deleting c_havok_world_removal_listener
// @retail 0x2777f0 destructor c_havok_world_removal_listener

// Creates collision agents and releases those for pairs with a fixed body as island activity changes.
// @retail 0x278b40 deleting
c_havok_island_listener::~c_havok_island_listener()
{
}

void __cdecl havok_array_double_capacity(void *array, long element_size);

struct s_havok_retained_entities
{
	long *data;
	long count;
	long capacity;

	s_havok_retained_entities() : data(NULL), count(0), capacity(0x80000000) {}

	__forceinline void append(long value)
	{
		if (count == (capacity & 0x7fffffff))
			havok_array_double_capacity(this, sizeof(long));
		data[count++] = value;
	}

	~s_havok_retained_entities()
	{
		if (!(capacity & 0x80000000))
			g_havok_memory_allocator->allocate((long)data, (capacity & 0x7fffffff) * sizeof(long), 0x12);
	}
};

class c_havok_pair_test_target
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual bool test(void *first, void *second) { return false; }
};

class c_havok_pair_filter_callback : public c_sized_reference_base
{
public:
	c_havok_pair_filter_callback() { target = NULL; }
	virtual hkBool test(void *first, void *second);
	c_havok_pair_test_target *target;
};

class c_havok_contact_listener
{
public:
	virtual void event0(void *event) = 0;
	virtual void event1(void *event) = 0;
	virtual void event2(void *event) {}
};

class c_havok_component_listener : public c_havok_entity_activity_listener, public c_havok_contact_listener
{
public:
	c_havok_component_listener();
	s_havok_retained_entities buffer;
	long index;
	byte active;
	c_havok_pair_filter_callback reference;
	virtual bool test(s_havok_overlap_body *first, s_havok_overlap_body *second);
	virtual void event0(void *event);
	virtual void event1(void *arg_0);
	virtual void event2(void *event);
	virtual void slot1(hkEntity *entity);
	virtual void slot2(hkEntity *entity);

};

struct s_havok_contact_removal_event
{
	byte field_0[8];
	hkEntity *entity_a;
	hkEntity *entity_b;
	hkEntity *receiving_entity;
};

void havok_contact_remove_by_id(hkEntity const *arg_0, hkEntity const *arg_1,
	s_havok_component *arg_2, short const *arg_3);

// @retail 0x278030
void c_havok_component_listener::event1(void *arg_0)
{
	s_havok_contact_removal_event *local_0 = (s_havok_contact_removal_event *)arg_0;
	hkEntity *local_1 = local_0->entity_a;
	hkEntity *local_2 = local_0->entity_b;
	long local_3 = havok_entity_property_get(local_1, 0x2001);
	long local_4 = havok_entity_property_get(local_2, 0x2001);
	if (local_0->receiving_entity == local_1)
	{
		s_havok_component *local_5 = havok_component_get(local_3);
		if (*(byte *)((byte *)local_5 + 4) & 1)
			havok_contact_remove_by_id(local_1, local_2, local_5, (short const *)local_0);
	}
	else
	{
		s_havok_component *local_6 = havok_component_get(local_4);
		if (*(byte *)((byte *)local_6 + 4) & 1)
			havok_contact_remove_by_id(local_2, local_1, local_6, (short const *)local_0);
	}
}

// @retail 0x277890 deleting c_havok_component_listener

// @retail 0x277820
hkBool c_havok_pair_filter_callback::test(void *first, void *second)
{
	hkBool result;
	result.m_bool = target->test(first, second);
	return result;
}

struct s_havok_entity_release_queue
{
	byte unknown00[8];
	c_havok_reference_counted **data;
	long count;
	long capacity;
	long index;
};

// Drops all remaining references to queued entities and resets the queue and cursor.
// @retail 0x278300
void havok_release_queued_entities(s_havok_entity_release_queue *references)
{
	while (references->index + 1 < references->count)
	{
		references->index++;
		havok_reference_remove(references->data[references->index]);
	}
	references->index = NONE;
	references->count = 0;
}

// Tracks rigid body activity, queues retained entities and updates contacts on their components.
// @retail 0x277840
c_havok_component_listener::c_havok_component_listener()
{
	reference.target = (c_havok_pair_test_target *)this;
	index = NONE;
	active = false;
	havok_release_queued_entities((s_havok_entity_release_queue *)this);
}

void object_wake_with_parents(long object_index);
void impact_bind_shape_contacts(long component_index);

// @retail 0x277990
void c_havok_component_listener::slot2(hkEntity *entity)
{
	long index = havok_entity_property_get(entity, 0x2001);
	if (index != NONE)
	{
		s_havok_component *component = havok_component_get(index);
		component->flags &= ~8;
		object_wake_with_parents(component->object_index);
		impact_bind_shape_contacts(index);
	}
}

void __cdecl havok_array_double_capacity(void *array, long element_size);
void havok_component_rigid_body_state_update(long index, s_havok_component *component);

__forceinline long havok_entity_lookup_component(hkEntity const *entity)
{
	long count = entity->m_property_count;
	for (long i = 0; i < count; i++)
	{
		if (entity->m_properties[i].m_key == 0x2001)
			return entity->m_properties[i].m_value.m_data;
	}
	return 0;
}

// @retail 0x2778e0
void c_havok_component_listener::slot1(hkEntity *entity)
{
	if (active)
	{
		((c_havok_reference_counted *)entity)->reference_count++;
		buffer.append((long)entity);
	}
	long index = havok_entity_lookup_component(entity);
	if (index != NONE)
	{
		s_havok_component *component = havok_component_get(index);
		if ((bool)component->is_in_world)
		{
			for (long i = 0; i < component->rigid_bodies.size; i++)
				havok_component_rigid_body_state_update(i, component);
		}
	}
}

struct s_havok_platform_rider
{
	byte unknown00[0xb8];
	long platform_index;
	long unknownbc;
	word flag0 : 1;
	word was_carried_by_platform : 1;
	word is_carried_by_platform : 1;
	word others : 13;
};

struct s_havok_platform_rider_header
{
	byte unknown00[8];
	s_havok_platform_rider *object;
};

// Allows shape motion from entity velocity unless the object rides a listed moving platform.
// @retail 0x279670
bool __cdecl havok_can_apply_shape_velocity(hkEntity *entity)
{
	long index = havok_entity_property_get(entity, 0x2001);
	bool result = true;
	if (index != NONE)
	{
		long object_index = havok_component_get(index)->object_index;
		s_havok_platform_rider *object = ((s_havok_platform_rider_header *)g_object_headers->data)[object_index & 0xffff].object;
		if ((bool)object->was_carried_by_platform || (bool)object->is_carried_by_platform)
		{
			long platform_index = object->platform_index;
			bool found = false;
			if (platform_index != NONE)
			{
				for (long i = 0; i < g_object_carrier_list->object_count; i++)
				{
					if (g_object_carrier_list->object_indices[i] == platform_index)
					{
						found = true;
						break;
					}
				}
			}
			result = !found;
		}
	}
	return result;
}

struct s_havok_overlap_body
{
	byte unknown00[0x18];
	long type;
	long unknown1c;
	hkEntity *entity;
};

struct s_havok_overlap_removal_event
{
	long unknown00;
	s_havok_overlap_body *body;
};

// @retail 0x278ae0
void c_havok_overlap_listener::slot4(void *context)
{
	library->detach(static_cast<c_havok_world_removal_listener *>(this));
	havok_reference_remove(this);
}

// @retail 0x278a70
void c_havok_overlap_listener::slot2(s_havok_overlap_removal_event *event)
{
	if (event->body->type == 1)
	{
		hkEntity *entity = event->body->entity;
		if (entity)
		{
			long index = havok_entity_property_get(entity, 0x2001);
			if (index != NONE)
			{
				s_havok_component *component = havok_component_get(index);
				component->outside_world_flags &= ~1;
			}
		}
	}
}

class c_havok_pair_agent
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void finish() {}
	virtual void release() {}
	long unknown04;
	c_havok_pair_agent *owner;
};

class c_havok_deactivator_kind
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual void slot5() {}
	virtual void slot6() {}
	virtual long type() { return 0; }
};

class c_havok_entity_deactivator_view
{
public:
	void update(long value);
	byte unknown00[0x54];
	c_havok_deactivator_kind *kind;
};

struct s_havok_collision_pair_entry
{
	byte *first;
	byte *second;
	c_havok_pair_agent *resource;
	long search_step_count;
};

struct s_havok_island_collision_view
{
	byte unknown00[0x20];
	class c_havok_collision_world_view *context;
	byte unknown24[0x3c - 0x24];
	c_havok_entity_deactivator_view **items;
	long item_count;
	byte unknown44[0x24];
	s_havok_collision_pair_entry *entries;
	long count;
};

__forceinline hkRigidBody *havok_pair_get_rigid_body(byte *contact)
{
	s_havok_overlap_body *body = (s_havok_overlap_body *)(contact - 0x10);
	return body->type == 1 ? (hkRigidBody *)body->entity : NULL;
}

// @retail 0x278da0
void c_havok_island_listener::slot2(s_havok_island_collision_view *group)
{
	for (long i = 0; i < group->count; i++)
	{
		if (havok_pair_get_rigid_body(group->entries[i].first)->m_fixed || havok_pair_get_rigid_body(group->entries[i].second)->m_fixed)
		{
			c_havok_pair_agent *resource = group->entries[i].resource;
			if (resource)
			{
				c_havok_pair_agent *owner = resource->owner;
				resource->release();
				owner->finish();
			}
			group->entries[i].resource = NULL;
		}
	}
	for (long i = 0; i < group->item_count; i++)
	{
		if (group->items[i]->kind->type() == 2)
			group->items[i]->update(1);
	}
}

class c_havok_body_pair_filter
{
public:
	virtual hkBool test0(s_havok_overlap_body *first, s_havok_overlap_body *second) { return hkBool(); }
	virtual hkBool test1(s_havok_overlap_body *first, s_havok_overlap_body *second) { return hkBool(); }
};

struct s_havok_pair_filter_view
{
	byte unknown00[8];
	byte body_pair_filter[4];
};

struct s_havok_agent_dispatcher;

class c_havok_contact_manager_factory
{
public:
	virtual void slot0() {}
	virtual c_havok_pair_agent *create(s_havok_overlap_body *first, s_havok_overlap_body *second,
		s_havok_agent_dispatcher *dispatch) { return NULL; }
};

typedef c_havok_pair_agent *(__cdecl *function_278b60_create)(s_havok_overlap_body *, s_havok_overlap_body *,
	s_havok_agent_dispatcher *, c_havok_pair_agent *);

struct s_havok_collision_dispatch_table
{
	byte unknown00[0xc];
	c_havok_contact_manager_factory *factories[64];
	byte unknown10c[0x80];
	function_278b60_create callbacks[1024];
};

struct s_havok_agent_dispatcher
{
	s_havok_collision_dispatch_table *table;
};

class c_havok_collision_world_view
{
public:
	c_havok_body_pair_filter *filter();
	byte unknown00[0xcc];
	s_havok_agent_dispatcher *dispatch;
	s_havok_pair_filter_view *filter_object;
};

class c_havok_shape_type_query
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual long type() { return 0; }
};

struct c_transformed_point
{
	__m128 value;
	void transform(const void *matrix, const __m128 *point);
};

struct s_havok_contact_shape
{
	c_havok_shape_type_query *shape;
	long unknown04;
	byte *transform;
};

struct s_havok_contact_alignment_test
{
	byte unknown00[8];
	s_havok_contact_shape *first;
	s_havok_contact_shape *second;
	long unknown10;
	__m128 *plane;
};

struct s_havok_triangle_vertices
{
	byte unknown00[0x20];
	__m128 points[3];
};

// Accepts contacts without a triangle or with an absolute normal dot product of at least 0.577.
// @retail 0x2792c0
bool havok_contact_is_face_on(s_havok_contact_alignment_test *context)
{
	bool first = context->first->shape->type() == 0x18;
	bool second = context->second->shape->type() == 0x18;
	bool result = true;
	if (first || second)
	{
		s_havok_contact_shape *contact = first ? context->first : context->second;
		s_havok_triangle_vertices *vertices = (s_havok_triangle_vertices *)contact->shape;
		__m128 edge0 = _mm_sub_ps(vertices->points[1], vertices->points[0]);
		__m128 edge1 = _mm_sub_ps(vertices->points[2], vertices->points[0]);
		__m128 right = _mm_mul_ps(_mm_shuffle_ps(edge0, edge0, 0xd2), _mm_shuffle_ps(edge1, edge1, 0xc9));
		__m128 left = _mm_mul_ps(_mm_shuffle_ps(edge0, edge0, 0xc9), _mm_shuffle_ps(edge1, edge1, 0xd2));
		c_transformed_point normal;
		normal.value = _mm_sub_ps(left, right);
		normal.transform(contact->transform + 0x20, &normal.value);
		__m128 squares = _mm_mul_ps(normal.value, normal.value);
		__m128 sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
		__m128 inverse = _mm_rsqrt_ss(sum);
		__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
		__m128 scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
		normal.value = _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), normal.value);
		__m128 product = _mm_mul_ps(normal.value, context->plane[1]);
		__m128 dot = _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product));
		real value;
		_mm_store_ss(&value, dot);
		if (0.577 > fabs(value))
			result = false;
		else
			result = true;
	}
	return result;
}

// @retail 0x278b60
void c_havok_island_listener::slot1(s_havok_island_collision_view *group)
{
	for (long i = 0; i < group->count; i++)
	{
		s_havok_collision_pair_entry *entry = &group->entries[i];
		if (!entry->resource)
		{
			s_havok_overlap_body *first = (s_havok_overlap_body *)(entry->first - 0x10);
			s_havok_overlap_body *second = (s_havok_overlap_body *)(group->entries[i].second - 0x10);
			hkRigidBody *first_body = first->type == 1 ? (hkRigidBody *)first->entity : NULL;
			hkRigidBody *second_body = second->type == 1 ? (hkRigidBody *)second->entity : NULL;
			c_havok_collision_world_view *context = group->context;
			if (context->filter_object && !((c_havok_body_pair_filter *)context->filter_object->body_pair_filter)->test0(first, second).m_bool)
			{
				group->entries[i].resource = NULL;
				continue;
			}
			s_havok_agent_dispatcher *dispatch = group->context->dispatch;
			c_havok_pair_agent *owner = dispatch->table->factories[*((char *)first_body + 0x48) * 8 + *((char *)second_body + 0x48)]->create(first, second, dispatch);
			dispatch = group->context->dispatch;
			s_havok_collision_dispatch_table *table = dispatch->table;
			long first_shape = (*(c_havok_shape_type_query **)first)->type();
			long second_shape = (*(c_havok_shape_type_query **)second)->type();
			function_278b60_create create = table->callbacks[first_shape * 32 + second_shape];
			s_havok_collision_pair_entry *destination = &group->entries[i];
			destination->resource = create(first, second, dispatch, owner);
			c_havok_pair_agent **resource = &group->entries[i].resource;
			if (*resource && (*resource)->owner)
			{
				hkRigidBody *active_first = first->type == 1 ? (hkRigidBody *)first->entity : NULL;
				hkRigidBody *active_second = second->type == 1 ? (hkRigidBody *)second->entity : NULL;
				if ((active_first->m_motion->kind_code() != 6 && !active_first->m_fixed) ||
					(active_second->m_motion->kind_code() != 6 && !active_second->m_fixed))
				{
					if (group->context->filter()->test1(first, second).m_bool)
						group->entries[i].search_step_count = 0;
					else
						group->entries[i].search_step_count = NONE;
				}
				else
					group->entries[i].search_step_count = NONE;
			}
			else
			{
				*resource = NULL;
				owner->finish();
			}
		}
	}
	for (long i = 0; i < group->item_count; i++)
	{
		if (group->items[i]->kind->type() == 1)
			group->items[i]->update(2);
	}
}

long havok_overflow_bytes_used(void);
void *g_havok_narrow_phase_island;
void *g_havok_merging_island;
long g_havok_narrow_phase_start_overflow_bytes;
long g_havok_island_merge_start_overflow_bytes;
bool g_havok_island_recovery_pending;

struct s_havok_island_overflow_state
{
	byte unknown00[0xae];
	bool changed;
};

// Records the current island and overflow bytes in use before narrow phase collision detection.
// @retail 0x278e60
void __cdecl havok_narrow_phase_track(void *context)
{
	g_havok_narrow_phase_island = context;
	g_havok_narrow_phase_start_overflow_bytes = havok_overflow_bytes_used();
}

// Clears the current island and requests recovery if overflow usage changed during collision detection.
// @retail 0x278e80
void __cdecl havok_narrow_phase_end_tracking(s_havok_island_overflow_state *state)
{
	g_havok_narrow_phase_island = NULL;
	if (havok_overflow_bytes_used() - g_havok_narrow_phase_start_overflow_bytes)
	{
		state->changed = true;
		g_havok_island_recovery_pending = true;
	}
}

// Records the first island and overflow bytes in use before joining two islands.
// @retail 0x278eb0
void __cdecl havok_island_merge_begin_tracking(void *context)
{
	g_havok_merging_island = context;
	g_havok_island_merge_start_overflow_bytes = havok_overflow_bytes_used();
}

// Clears the merging island and requests recovery if overflow usage changed during the merge.
// @retail 0x278ed0
void __cdecl havok_island_merge_end_tracking(s_havok_island_overflow_state *state)
{
	g_havok_merging_island = NULL;
	if (havok_overflow_bytes_used() - g_havok_island_merge_start_overflow_bytes)
	{
		state->changed = true;
		g_havok_island_recovery_pending = true;
	}
}

struct s_havok_island_entities
{
	byte unknown00[0x40];
	long count;
};

struct s_havok_world_islands
{
	byte unknown00[8];
	s_havok_island_entities **first;
	long first_count;
	long unknown10;
	s_havok_island_entities **second;
	long second_count;
};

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

// Advances to the next entity across active islands, inactive islands or both, skipping empty islands.
// @retail 0x2797a0
bool havok_island_entity_iterator_next(s_havok_island_entity_iterator *iterator)
{
	bool result = false;
	if (iterator->group == NONE)
	{
		iterator->group = 0;
		iterator->index = 0;
		if (iterator->mode == 1)
			iterator->second = true;
	}
	else
		iterator->index++;
	if (!iterator->second)
	{
		s_havok_world_islands *groups = iterator->groups;
		while (iterator->group < iterator->groups->first_count)
		{
			if (iterator->index < groups->first[iterator->group]->count)
			{
				result = true;
				break;
			}
			iterator->group++;
			iterator->index = 0;
		}
		if (!result)
		{
			iterator->second = true;
			iterator->group = 0;
			iterator->index = 0;
		}
	}
	if (iterator->second && (iterator->mode == 2 || iterator->mode == 1))
	{
		s_havok_world_islands *groups = iterator->groups;
		while (iterator->group < iterator->groups->second_count)
		{
			if (iterator->index < groups->second[iterator->group]->count)
			{
				result = true;
				break;
			}
			iterator->group++;
			iterator->index = 0;
		}
	}
	return result;
}

class c_havok_motion_type_query
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual void slot5() {}
	virtual long type() { return 0; }
};

long havok_entity_component_index_get(hkEntity const *entity);

// @retail 0x278200
bool c_havok_component_listener::test(s_havok_overlap_body *first, s_havok_overlap_body *second)
{
	hkRigidBody *first_body = first->type == 1 ? (hkRigidBody *)first->entity : NULL;
	hkRigidBody *second_body = second->type == 1 ? (hkRigidBody *)second->entity : NULL;
	bool result = false;
	if (first_body && second_body)
	{
		if (first_body->m_fixed || second_body->m_fixed ||
			((c_havok_motion_type_query *)first_body->m_motion)->type() == 6 ||
			((c_havok_motion_type_query *)second_body->m_motion)->type() == 6)
			result = true;
		else
		{
			long first_index = havok_entity_component_index_get((hkEntity *)first_body);
			if (first_index != NONE)
			{
				long second_index = havok_entity_component_index_get((hkEntity *)second_body);
				if (second_index != NONE)
				{
					long first_object = havok_component_get(first_index)->object_index;
					// Retail checks both indices, then uses the first for both lookups.
					long second_object = havok_component_get(first_index)->object_index;
					s_object_header_view *first_header = &((s_object_header_view *)g_object_headers->data)[first_object & 0xffff];
					s_object_header_view *second_header = &((s_object_header_view *)g_object_headers->data)[second_object & 0xffff];
					bool neither = first_header->type != 1 && second_header->type != 1;
					if ((first_header->type == 1 || second_header->type == 1) &&
						first_header->type != second_header->type || neither)
						result = true;
					else
						result = false;
				}
			}
		}
	}
	return result;
}

struct s_havok_material_body;
class c_havok_contact_manager_view;
class c_havok_impact_shape_view;
struct s_scale_definition;
struct s_scale_owner
{
	byte unknown00[0x3c];
	s_scale_definition *definition;
	real get_inverse_scale() const;
};
struct s_havok_contact_body_link
{
	void *field_0;
	byte field_4[8];
	s_havok_contact_body_link *parent;
	byte field_10[8];
	long collidable_kind;
	long field_1c;
	hkEntity *entity;
};
struct s_havok_contact_added_event
{
	short contact_id;
	byte field_2[2];
	c_havok_contact_manager_view *contact_manager;
	s_havok_contact_body_link *body_a;
	s_havok_contact_body_link *second_body;
	hkEntity *receiving_entity;
	byte field_14[0xc];
	long is_rejected;
};
bool havok_mass_ratio_is_extreme(real arg_0, real arg_1);
void __cdecl havok_contact_compute_mass_scales(s_scale_owner const *arg_0, s_scale_owner const *arg_1, real *arg_2, real *arg_3);
void __cdecl havok_contact_set_mass_scales(void *arg_0, hkEntity *arg_1, hkEntity *arg_2, real arg_3, real arg_4);
long __stdcall havok_component_record_contact_and_impact(void *arg_0, bool arg_1, real arg_2,
	c_havok_contact_manager_view *arg_3, short arg_4, s_havok_material_body *arg_5, s_havok_material_body *arg_6,
	hkEntity *arg_7, hkEntity *arg_8, c_havok_impact_shape_view **arg_9);

PRIVATE __forceinline hkEntity *havok_contact_get_root_entity(s_havok_contact_body_link *arg_0)
{
	while (arg_0->parent) arg_0 = arg_0->parent;
	return arg_0->collidable_kind == 1 ? arg_0->entity : NULL;
}

// @retail 0x277a00
void c_havok_component_listener::event0(void *arg_0)
{
	s_havok_contact_added_event *local_0 = (s_havok_contact_added_event *)arg_0;
	if (local_0->is_rejected != 1)
	{
		hkEntity *local_1 = havok_contact_get_root_entity(local_0->body_a);
		hkEntity *local_2 = havok_contact_get_root_entity(local_0->second_body);
		if (local_1 && local_2)
		{
			real local_3 = 1.0f;
			real local_4 = 1.0f;
			if (*((byte *)local_1 + 0x48) == 1 && *((byte *)local_2 + 0x48) == 1 &&
				((hkRigidBody *)local_1)->m_motion->kind_code() != 6 &&
				((hkRigidBody *)local_1)->m_motion->kind_code() != 7 &&
				((hkRigidBody *)local_2)->m_motion->kind_code() != 6 &&
				((hkRigidBody *)local_2)->m_motion->kind_code() != 7 &&
				havok_mass_ratio_is_extreme(((s_scale_owner *)local_1)->get_inverse_scale(),
					((s_scale_owner *)local_2)->get_inverse_scale()))
			{
				havok_contact_compute_mass_scales((s_scale_owner *)local_1, (s_scale_owner *)local_2, &local_3, &local_4);
				havok_contact_set_mass_scales(local_0->contact_manager, local_1, local_2, local_3, local_4);
			}
			if (local_0->receiving_entity == local_1)
				havok_component_record_contact_and_impact(this, false, local_3, local_0->contact_manager, local_0->contact_id,
					(s_havok_material_body *)local_0->body_a, (s_havok_material_body *)local_0->second_body,
					local_1, local_2, (c_havok_impact_shape_view **)local_0->second_body);
			else
				havok_component_record_contact_and_impact(this, true, local_4, local_0->contact_manager, local_0->contact_id,
					(s_havok_material_body *)local_0->second_body, (s_havok_material_body *)local_0->body_a,
					local_2, local_1, (c_havok_impact_shape_view **)local_0->body_a);
		}
	}
}

struct s_havok_pair_update_event
{
    byte field_0[4];
    s_havok_contact_body_link *body_a;
    s_havok_contact_body_link *body_b;
    byte field_c[4];
    hkEntity *receiving_entity;
};
struct s_havok_contact_update_event;
void havok_component_refresh_pair_contacts(s_havok_contact_update_event *arg_0, s_havok_component *arg_1, long arg_2,
    long arg_3, long arg_4, long arg_5);
long havok_entity_property_2002_get(hkEntity const *arg_0);

// @retail 0x278100
void c_havok_component_listener::event2(void *arg_0)
{
    s_havok_pair_update_event *local_0 = (s_havok_pair_update_event *)arg_0;
    hkEntity *local_1 = havok_contact_get_root_entity(local_0->body_a);
    hkEntity *local_2 = havok_contact_get_root_entity(local_0->body_b);
    if (local_1 && local_2)
    {
        long local_3 = havok_entity_component_index_get(local_1);
        long local_4 = havok_entity_component_index_get(local_2);
        long local_5 = havok_entity_property_2002_get(local_1);
        long local_6 = havok_entity_property_2002_get(local_2);
        if (local_0->receiving_entity == local_1)
        {
            s_havok_component *local_7 = havok_component_get(local_3);
            if (local_7->flags & 1)
                havok_component_refresh_pair_contacts((s_havok_contact_update_event *)local_0, local_7, local_3, local_4, local_5, local_6);
        }
        else
        {
            s_havok_component *local_8 = havok_component_get(local_4);
            if (local_8->flags & 1)
                havok_component_refresh_pair_contacts((s_havok_contact_update_event *)local_0, local_8, local_4, local_3, local_6, local_5);
        }
    }
}
