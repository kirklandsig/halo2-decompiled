// @flags /O2 /Gr /arch:SSE
// The listeners through which the physics world tells the game what happens to the bodies of its objects:
// contacts that come and go, bodies that wake or fall asleep, and islands (groups of bodies that touch) that
// do. It also holds two tests about the collisions of fast bodies, the watch for islands that need too much
// memory, and the walk over all bodies. Havok is a third-party physics library.
#include "base_definitions.h"
#include "globals.h"
#include "boundary_overlap_listener.h"
#include "havok_sized_reference.h"
#include "havok_components.h"
#include "object_list.h"
#include "slot_handler.h"
#include <xmmintrin.h>
#include <math.h>

struct s_havok_overlap_removal_event;
struct s_havok_overlap_body;
struct s_havok_island_collision_view;
class c_havok_world_listener_list
{
public:
	void detach(void *callback);
};

// Told when a body falls asleep (slot1) or wakes (slot2).
class c_havok_entity_activity_listener
{
public:
	virtual ~c_havok_entity_activity_listener();
	virtual void slot1(hkEntity *entity) = 0;
	virtual void slot2(hkEntity *entity) = 0;
};

// Told when an island wakes (slot1) or falls asleep (slot2).
class c_havok_island_listener
{
public:
	virtual ~c_havok_island_listener();
	virtual void slot1(s_havok_island_collision_view *group);
	virtual void slot2(s_havok_island_collision_view *group);
};

// @retail 0x2777d0 deleting
c_havok_entity_activity_listener::~c_havok_entity_activity_listener()
{
}

// @retail 0x277800 deleting c_havok_world_removal_listener
// @retail 0x2777f0 destructor c_havok_world_removal_listener

// @retail 0x278b40 deleting
c_havok_island_listener::~c_havok_island_listener()
{
}

void __cdecl havok_array_double_capacity(void *array, long element_size);

// The bodies that fell asleep during a step, each with a reference held. The slot of the allocator that is
// named allocate releases a block.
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

// The physics world asks this object which pairs of bodies get the search for the time within a step at which
// they first touch (havok_narrow_phase_search_pairs). It hands the question to its target.
class c_havok_pair_filter_callback : public c_sized_reference_base
{
public:
	c_havok_pair_filter_callback() { target = NULL; }
	virtual hkBool test(void *first, void *second);
	c_havok_pair_test_target *target;
};

// Told when a contact is added (event0), removed (event1) or updated (event2).
class c_havok_contact_listener
{
public:
	virtual void event0(void *event) = 0;
	virtual void event1(void *event) = 0;
	virtual void event2(void *event) {}
};

// The listener of all bodies of game objects (g_havok_component_listener). Its start is also read as an
// s_havok_entity_release_queue: index is the last body of buffer that was released. While active is set,
// which is during a step, the bodies that fall asleep are collected in buffer.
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
	virtual void event1(void *event);
	virtual void event2(void *event);
	virtual void slot1(hkEntity *entity);
	virtual void slot2(hkEntity *entity);
};

// receiving_entity is the one of the two bodies whose listener is called.
struct s_havok_contact_removal_event
{
	byte field_0[8];
	hkEntity *entity_a;
	hkEntity *entity_b;
	hkEntity *receiving_entity;
};

void havok_contact_remove_by_id(hkEntity const *entity_a, hkEntity const *entity_b,
	s_havok_component *component, short const *contact_id);

// Takes a contact that ended out of the contact list of the receiving body's component. Property 0x2001 of a
// body is the index of its component, and the event starts with the contact's id. Only a component with flag
// 1 keeps contacts; the flag is read as a byte to match the original's code.
// @retail 0x278030
void c_havok_component_listener::event1(void *event)
{
	s_havok_contact_removal_event *removal = (s_havok_contact_removal_event *)event;
	hkEntity *body_a = removal->entity_a;
	hkEntity *body_b = removal->entity_b;
	long component_index_a = havok_entity_property_get(body_a, 0x2001);
	long component_index_b = havok_entity_property_get(body_b, 0x2001);
	if (removal->receiving_entity == body_a)
	{
		s_havok_component *component_a = havok_component_get(component_index_a);
		if (*(byte *)((byte *)component_a + 4) & 1)
			havok_contact_remove_by_id(body_a, body_b, component_a, (short const *)removal);
	}
	else
	{
		s_havok_component *component_b = havok_component_get(component_index_b);
		if (*(byte *)((byte *)component_b + 4) & 1)
			havok_contact_remove_by_id(body_b, body_a, component_b, (short const *)removal);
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

// Drops the references to the bodies of the queue that were not released yet, and empties the queue.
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

// The listener is also the target of its own pair filter.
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

// A body woke: clears the component's flag 8, wakes the object with its parents and links the component's
// joints to impacts again.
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

// The index of the component that a body belongs to, 0 when the body has no such property.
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

// A body fell asleep: keeps it for the end of the step and stores the last motion of all bodies of its
// component, if the component is in the world.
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

// The fields of an object that say which moving platform carries it.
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

// Tells whether the shape of a fast body may be swept along its velocity. It may not while a platform of
// g_object_carrier_list carries the body's object.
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

// One side of a pair: the body's shape comes first, and entity is a rigid body when type is 1. The entries of
// an island point 0x10 bytes into it.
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

// The world is being destroyed: the listener leaves the world's list and drops a reference to itself.
// @retail 0x278ae0
void c_havok_overlap_listener::slot4(void *context)
{
	library->detach(static_cast<c_havok_world_removal_listener *>(this));
	havok_reference_remove(this);
}

// A body is back inside the world: clears the mark on its component that havok_boundary_on_overlap set.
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

// The agent that finds the contacts of one pair. Its owner is the contact manager of the pair.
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

// An island: items are its bodies and entries its pairs. search_step_count belongs to the search for the time
// of the first contact; NONE turns that search off for the pair.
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

// The rigid body of one side of an island's pair, null when that side is no rigid body.
__forceinline hkRigidBody *havok_pair_get_rigid_body(byte *contact)
{
	s_havok_overlap_body *body = (s_havok_overlap_body *)(contact - 0x10);
	return body->type == 1 ? (hkRigidBody *)body->entity : NULL;
}

// An island fell asleep: releases the agents of all pairs with a fixed body, and gives each body that has a
// deactivator of its own (type 2) the shared one (type 1). slot1 undoes both.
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

// Which function creates the agent of a pair, for 32 x 32 shape types, and which factory creates its contact
// manager, for 8 x 8 kinds of body.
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

// Tells whether a body hits a collision surface nearly head on: the angle between the normal of the
// contact and that of the surface is at most about 55 degrees, either way round (a cosine of at least 0.577).
// Without a surface shape (type 0x18) in the pair the answer is true. The normal is brought to length 1 with
// the processor's estimate of 1 / sqrt, improved by one step.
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

// An island woke: creates the missing agents of its pairs. A pair that the world's collision filter refuses,
// or for which no agent can be made, stays without one. The pair filter decides about the search for the time
// of the first contact, but a pair of fixed or keyframed bodies (motion kind 6) never gets it. Bodies with
// the shared deactivator (type 1) then get one of their own (type 2).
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

// An island. changed asks havok_recover_pending_islands to take care of it.
struct s_havok_island_overflow_state
{
	byte unknown00[0xae];
	bool changed;
};

// Remembers the island whose collisions are found next and how much overflow memory is in use before that.
// @retail 0x278e60
void __cdecl havok_narrow_phase_track(void *context)
{
	g_havok_narrow_phase_island = context;
	g_havok_narrow_phase_start_overflow_bytes = havok_overflow_bytes_used();
}

// The collisions of the island are found. If that changed the use of overflow memory, the island needs more
// than the normal memory, and havok_recover_pending_islands is asked to take objects out of it.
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

// The same for the joining of two islands. context is the first of them.
// @retail 0x278eb0
void __cdecl havok_island_merge_begin_tracking(void *context)
{
	g_havok_merging_island = context;
	g_havok_island_merge_start_overflow_bytes = havok_overflow_bytes_used();
}

// The islands are joined. A change in the use of overflow memory marks the island as above.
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

// The world's two lists of islands: first are the active ones, second the inactive ones.
struct s_havok_world_islands
{
	byte unknown00[8];
	s_havok_island_entities **first;
	long first_count;
	long unknown10;
	s_havok_island_entities **second;
	long second_count;
};

// The place in a walk over all bodies. A walk starts with group and index NONE and second false. mode is 0
// for the active islands, 1 for the inactive ones and 2 for both; group is the island and index the body.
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

// Goes on to the next body and skips empty islands. Returns false at the end of the walk.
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

// Tells whether a pair of bodies gets the search for the time of its first contact. A pair with a fixed or
// keyframed body (motion kind 6) always does. The test for two movable bodies compares their object types and
// seems meant to leave out pairs of vehicles (type 1). The original looks up the first body's object twice,
// which is kept: the search is left out whenever the first body is a vehicle's, whatever the second one is.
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
					// the first body's component again, as in the original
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
// One side of a contact. A shape inside another one has a parent; the outermost one knows the entity.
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
bool havok_mass_ratio_is_extreme(real numerator, real denominator);
void __cdecl havok_contact_compute_mass_scales(s_scale_owner const *body_a, s_scale_owner const *body_b, real *scale_a, real *scale_b);
void __cdecl havok_contact_set_mass_scales(void *contact_manager, hkEntity *body_a, hkEntity *body_b, real scale_a, real scale_b);
long __stdcall havok_component_record_contact_and_impact(void *listener, bool is_second_body, real mass_scale,
	c_havok_contact_manager_view *contact_manager, short contact_id, s_havok_material_body *own_side, s_havok_material_body *other_side,
	hkEntity *own_body, hkEntity *other_body, c_havok_impact_shape_view **other_shape);

// The rigid body that a side of a contact belongs to, null when it belongs to something else.
PRIVATE __forceinline hkEntity *havok_contact_get_root_entity(s_havok_contact_body_link *side)
{
	while (side->parent) side = side->parent;
	return side->collidable_kind == 1 ? side->entity : NULL;
}

// A contact was added: records it, with its impact, in the component of the receiving body. If both bodies
// can move and one is far heavier than the other, their masses are scaled for this contact first. The motion
// kinds 6 and 7 are keyframed and fixed. get_inverse_scale gives the mass of a body here.
// @retail 0x277a00
void c_havok_component_listener::event0(void *event)
{
	s_havok_contact_added_event *added = (s_havok_contact_added_event *)event;
	if (added->is_rejected != 1)
	{
		hkEntity *first_body = havok_contact_get_root_entity(added->body_a);
		hkEntity *other_body = havok_contact_get_root_entity(added->second_body);
		if (first_body && other_body)
		{
			real first_scale = 1.0f;
			real other_scale = 1.0f;
			if (*((byte *)first_body + 0x48) == 1 && *((byte *)other_body + 0x48) == 1 &&
				((hkRigidBody *)first_body)->m_motion->kind_code() != 6 &&
				((hkRigidBody *)first_body)->m_motion->kind_code() != 7 &&
				((hkRigidBody *)other_body)->m_motion->kind_code() != 6 &&
				((hkRigidBody *)other_body)->m_motion->kind_code() != 7 &&
				havok_mass_ratio_is_extreme(((s_scale_owner *)first_body)->get_inverse_scale(),
					((s_scale_owner *)other_body)->get_inverse_scale()))
			{
				havok_contact_compute_mass_scales((s_scale_owner *)first_body, (s_scale_owner *)other_body, &first_scale, &other_scale);
				havok_contact_set_mass_scales(added->contact_manager, first_body, other_body, first_scale, other_scale);
			}
			if (added->receiving_entity == first_body)
				havok_component_record_contact_and_impact(this, false, first_scale, added->contact_manager, added->contact_id,
					(s_havok_material_body *)added->body_a, (s_havok_material_body *)added->second_body,
					first_body, other_body, (c_havok_impact_shape_view **)added->second_body);
			else
				havok_component_record_contact_and_impact(this, true, other_scale, added->contact_manager, added->contact_id,
					(s_havok_material_body *)added->second_body, (s_havok_material_body *)added->body_a,
					other_body, first_body, (c_havok_impact_shape_view **)added->body_a);
		}
	}
}

// The same start as s_havok_contact_update_event, which havok_component_refresh_pair_contacts reads.
struct s_havok_pair_update_event
{
    byte field_0[4];
    s_havok_contact_body_link *body_a;
    s_havok_contact_body_link *body_b;
    byte field_c[4];
    hkEntity *receiving_entity;
};
struct s_havok_contact_update_event;
void havok_component_refresh_pair_contacts(s_havok_contact_update_event *event, s_havok_component *component, long component_index,
    long other_component_index, long rigid_body_index, long other_rigid_body_index);
long havok_entity_property_2002_get(hkEntity const *entity);

// The contacts of a pair were updated: refreshes them in the component of the receiving body, if that
// component keeps contacts (flag 1). Property 0x2002 of a body is its place in its component.
// @retail 0x278100
void c_havok_component_listener::event2(void *event)
{
    s_havok_pair_update_event *update = (s_havok_pair_update_event *)event;
    hkEntity *first_body = havok_contact_get_root_entity(update->body_a);
    hkEntity *second_body = havok_contact_get_root_entity(update->body_b);
    if (first_body && second_body)
    {
        long first_component_index = havok_entity_component_index_get(first_body);
        long second_component_index = havok_entity_component_index_get(second_body);
        long first_body_index = havok_entity_property_2002_get(first_body);
        long second_body_index = havok_entity_property_2002_get(second_body);
        if (update->receiving_entity == first_body)
        {
            s_havok_component *first_component = havok_component_get(first_component_index);
            if (first_component->flags & 1)
                havok_component_refresh_pair_contacts((s_havok_contact_update_event *)update, first_component, first_component_index, second_component_index, first_body_index, second_body_index);
        }
        else
        {
            s_havok_component *second_component = havok_component_get(second_component_index);
            if (second_component->flags & 1)
                havok_component_refresh_pair_contacts((s_havok_contact_update_event *)update, second_component, second_component_index, first_component_index, second_body_index, first_body_index);
        }
    }
}
