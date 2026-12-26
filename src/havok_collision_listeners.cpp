// @flags /O2 /Gr /arch:SSE
// Havok listeners update game objects as contacts change and bodies or whole groups of bodies
// (islands) wake or fall asleep. They also track overflow memory use during collision detection and
// island merges. The game can walk the bodies of active islands, inactive islands or both.
#include "object_kinds.h"
#include "base_definitions.h"
#include "havok_body_mass.h"
#include "globals.h"
#include "boundary_overlap_listener.h"
#include "havok_sized_reference.h"
#include "havok_components.h"
#include "object_carrier_list.h"
#include "slot_handler.h"
#include <xmmintrin.h>
#include <math.h>
#include "havok_collision_listeners.h"
#include "havok_growable_array.h"
#include "simulation_entity_create.h"
#include "impacts.h"
#include "havok_overflow_usage.h"
#include "havok_contact_mass_scaling.h"
#include "havok_contact_creation.h"

enum
{
	_havok_memory_tag_array = 0x12,
	_havok_collidable_kind_rigid_body = 1,
	_havok_deactivator_kind_shared = 1,
	_havok_deactivator_kind_individual = 2,
	_havok_shape_kind_surface = 0x18,
	_havok_motion_kind_keyframed = 6,
	_havok_motion_kind_fixed = 7,
	_havok_island_walk_active = 0,
	_havok_island_walk_inactive = 1,
	_havok_island_walk_all = 2
};

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_havok_component_tracks_contacts_flag 1
#define k_havok_outside_world_flag 1
#define k_havok_overlap_body_pair_offset 0x10
#define k_havok_response_type_count 8
#define k_havok_shape_type_count 32
#define k_havok_face_on_min_normal_dot 0.577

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
	virtual void on_entity_deactivated(hkEntity *entity) = 0;
	virtual void on_entity_activated(hkEntity *entity) = 0;
};

// Island listeners list wake before sleep and entity listeners reverse that order.
class c_havok_island_listener
{
public:
	virtual ~c_havok_island_listener();
	virtual void on_island_activated(s_havok_island_collision_view *group);
	virtual void on_island_deactivated(s_havok_island_collision_view *group);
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

// The list holds a reference to each body that fell asleep during the step.
struct s_havok_retained_entities
{
	long *data;
	long count;
	long capacity;

	s_havok_retained_entities() : data(NULL), count(0), capacity(k_havok_array_unowned_flag) {}

	__forceinline void append(long value)
	{
		if (count == (capacity & k_havok_array_capacity_mask))
			havok_array_double_capacity(this, sizeof(long));
		data[count++] = value;
	}

	~s_havok_retained_entities()
	{
		if (!(capacity & k_havok_array_unowned_flag))
			g_havok_memory_allocator->release_block((long)data,
				(capacity & k_havok_array_capacity_mask) * sizeof(long), _havok_memory_tag_array);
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

class c_havok_contact_listener
{
public:
	virtual void on_contact_added(void *event) = 0;
	virtual void on_contact_removed(void *event) = 0;
	virtual void on_contacts_updated(void *event) {}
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
	virtual void on_contact_added(void *event);
	virtual void on_contact_removed(void *event);
	virtual void on_contacts_updated(void *event);
	virtual void on_entity_deactivated(hkEntity *entity);
	virtual void on_entity_activated(hkEntity *entity);
};

// receiving_entity is the one of the two bodies whose listener is called.
struct s_havok_contact_removal_event
{
	byte field_0[8];
	hkEntity *entity_a;
	hkEntity *entity_b;
	hkEntity *receiving_entity;
};

// Takes a contact that ended out of the contact list of the receiving body's component.
// The event starts with the contact's id. The contact-tracking flag is read as a byte
// to match the original's code.
// @retail 0x278030
void c_havok_component_listener::on_contact_removed(void *event)
{
	s_havok_contact_removal_event *removal = (s_havok_contact_removal_event *)event;
	hkEntity *body_a = removal->entity_a;
	hkEntity *body_b = removal->entity_b;
	long component_index_a = havok_entity_property_get(body_a, HAVOK_PROPERTY_COMPONENT_INDEX);
	long component_index_b = havok_entity_property_get(body_b, HAVOK_PROPERTY_COMPONENT_INDEX);
	if (removal->receiving_entity == body_a)
	{
		s_havok_component *component_a = havok_component_get(component_index_a);
		if (*(byte *)((byte *)component_a + 4) & k_havok_component_tracks_contacts_flag)
			havok_contact_remove_by_id(body_a, body_b, component_a, (short const *)removal);
	}
	else
	{
		s_havok_component *component_b = havok_component_get(component_index_b);
		if (*(byte *)((byte *)component_b + 4) & k_havok_component_tracks_contacts_flag)
			havok_contact_remove_by_id(body_b, body_a, component_b, (short const *)removal);
	}
}

// @retail 0x277890 deleting c_havok_component_listener

// Forwards the first-contact time search filter test to the target listener.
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

// A body woke: clears the component's flag 8, wakes the object with its parents and links the component's
// joints to impacts again.
// @retail 0x277990
void c_havok_component_listener::on_entity_activated(hkEntity *entity)
{
	long component_index = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	if (component_index != NONE)
	{
		s_havok_component *component = havok_component_get(component_index);
		component->flags &= ~8;
		object_wake_with_parents(component->object_index);
		impact_bind_shape_contacts(component_index);
	}
}

// The index of the component that a body belongs to, 0 when the body has no such property.
__forceinline long havok_entity_lookup_component(hkEntity const *entity)
{
	long count = entity->m_property_count;
	for (long i = 0; i < count; i++)
	{
		if (entity->m_properties[i].m_key == HAVOK_PROPERTY_COMPONENT_INDEX)
			return entity->m_properties[i].m_value.m_data;
	}
	return 0;
}

// During a step, the listener holds a reference to each body that falls asleep until the step ends.
// If the component is in the world, it saves every body's position and velocities even outside a step.
// @retail 0x2778e0
void c_havok_component_listener::on_entity_deactivated(hkEntity *entity)
{
	if (active)
	{
		((c_havok_reference_counted *)entity)->reference_count++;
		buffer.append((long)entity);
	}
	long component_index = havok_entity_lookup_component(entity);
	if (component_index != NONE)
	{
		s_havok_component *component = havok_component_get(component_index);
		if ((bool)component->is_in_world)
		{
			for (long rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
				havok_component_rigid_body_state_update(rigid_body_index, component);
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

// Blocks a velocity sweep if the object is or was carried by a platform still in g_object_carrier_list.
// @retail 0x279670
bool __cdecl havok_can_apply_shape_velocity(hkEntity *entity)
{
	long component_index = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	bool result = true;
	if (component_index != NONE)
	{
		long object_index = havok_component_get(component_index)->object_index;
		s_havok_platform_rider *object = ((s_havok_platform_rider_header *)g_object_headers->data)[object_index & 0xffff].object;
		if ((bool)object->was_carried_by_platform || (bool)object->is_carried_by_platform)
		{
			long platform_index = object->platform_index;
			bool found = false;
			if (platform_index != NONE)
			{
				for (long carrier_index = 0; carrier_index < g_object_carrier_list->object_count; carrier_index++)
				{
					if (g_object_carrier_list->object_indices[carrier_index] == platform_index)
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
	if (event->body->type == _havok_collidable_kind_rigid_body)
	{
		hkEntity *entity = event->body->entity;
		if (entity)
		{
			long component_index = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
			if (component_index != NONE)
			{
				s_havok_component *component = havok_component_get(component_index);
				component->outside_world_flags &= ~k_havok_outside_world_flag;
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
	s_havok_overlap_body *body = (s_havok_overlap_body *)(contact - k_havok_overlap_body_pair_offset);
	return body->type == _havok_collidable_kind_rigid_body ? (hkRigidBody *)body->entity : NULL;
}

// When an island sleeps, pairs involving a fixed body lose their agents. Bodies with individual
// deactivators switch to the shared one. On waking, on_island_activated tries to restore the agents.
// @retail 0x278da0
void c_havok_island_listener::on_island_deactivated(s_havok_island_collision_view *island)
{
	for (long i = 0; i < island->count; i++)
	{
		if (havok_pair_get_rigid_body(island->entries[i].first)->m_fixed ||
			havok_pair_get_rigid_body(island->entries[i].second)->m_fixed)
		{
			c_havok_pair_agent *agent = island->entries[i].resource;
			if (agent)
			{
				c_havok_pair_agent *contact_manager = agent->owner;
				agent->release();
				contact_manager->finish();
			}
			island->entries[i].resource = NULL;
		}
	}
	for (long i = 0; i < island->item_count; i++)
	{
		if (island->items[i]->kind->type() == _havok_deactivator_kind_individual)
			island->items[i]->update(_havok_deactivator_kind_shared);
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

// The two bodies' collision response types select a contact manager factory (8 by 8).
// Their shape types select the collision agent factory (32 by 32).
struct s_havok_collision_dispatch_table
{
	byte unknown00[0xc];
	c_havok_contact_manager_factory *factories[k_havok_response_type_count * k_havok_response_type_count];
	byte unknown10c[0x80];
	function_278b60_create callbacks[k_havok_shape_type_count * k_havok_shape_type_count];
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

// With no surface the contact passes. Otherwise take the first surface's first three vertices.
// The point transform adds its translation to their cross product before normalization.
// Compare the result with the contact normal in plane[1], accepting either sign of the dot product.
// @retail 0x2792c0
bool havok_contact_is_face_on(s_havok_contact_alignment_test *context)
{
	bool first_is_surface = context->first->shape->type() == _havok_shape_kind_surface;
	bool second_is_surface = context->second->shape->type() == _havok_shape_kind_surface;
	bool result = true;
	if (first_is_surface || second_is_surface)
	{
		s_havok_contact_shape *contact = first_is_surface ? context->first : context->second;
		s_havok_triangle_vertices *vertices = (s_havok_triangle_vertices *)contact->shape;
		__m128 edge0 = _mm_sub_ps(vertices->points[1], vertices->points[0]);
		__m128 edge1 = _mm_sub_ps(vertices->points[2], vertices->points[0]);
		__m128 right = _mm_mul_ps(_mm_shuffle_ps(edge0, edge0, 0xd2), _mm_shuffle_ps(edge1, edge1, 0xc9));
		__m128 left = _mm_mul_ps(_mm_shuffle_ps(edge0, edge0, 0xc9), _mm_shuffle_ps(edge1, edge1, 0xd2));
		c_transformed_point normal;
		normal.value = _mm_sub_ps(left, right);
		normal.transform(contact->transform + 0x20, &normal.value);
		__m128 squares = _mm_mul_ps(normal.value, normal.value);
		__m128 length_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
			_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
		__m128 inverse_length_estimate = _mm_rsqrt_ss(length_squared);
		__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f),
			_mm_mul_ss(_mm_mul_ss(length_squared, inverse_length_estimate), inverse_length_estimate));
		__m128 inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse_length_estimate), correction);
		normal.value = _mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, 0), normal.value);
		__m128 product = _mm_mul_ps(normal.value, context->plane[1]);
		__m128 dot = _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product));
		real normal_dot;
		_mm_store_ss(&normal_dot, dot);
		if (k_havok_face_on_min_normal_dot > fabs(normal_dot))
			result = false;
		else
			result = true;
	}
	return result;
}

// On waking, the island rebuilds missing agents for allowed pairs and replaces shared deactivators
// with individual ones. The pair filter can enable a first-contact time search only if at least
// one body is neither fixed nor keyframed.
// @retail 0x278b60
void c_havok_island_listener::on_island_activated(s_havok_island_collision_view *island)
{
	for (long i = 0; i < island->count; i++)
	{
		s_havok_collision_pair_entry *entry = &island->entries[i];
		if (!entry->resource)
		{
			s_havok_overlap_body *first = (s_havok_overlap_body *)(entry->first - k_havok_overlap_body_pair_offset);
			s_havok_overlap_body *second = (s_havok_overlap_body *)(island->entries[i].second - k_havok_overlap_body_pair_offset);
			hkRigidBody *first_body = first->type == _havok_collidable_kind_rigid_body ? (hkRigidBody *)first->entity : NULL;
			hkRigidBody *second_body = second->type == _havok_collidable_kind_rigid_body ? (hkRigidBody *)second->entity : NULL;
			c_havok_collision_world_view *context = island->context;
			// The world's collision filter decides whether the pair gets an agent at all.
			if (context->filter_object &&
				!((c_havok_body_pair_filter *)context->filter_object->body_pair_filter)->test0(first, second).m_bool)
			{
				island->entries[i].resource = NULL;
				continue;
			}
			s_havok_agent_dispatcher *dispatch = island->context->dispatch;
			// Each body's byte at 0x48 gives its collision response type.
			c_havok_pair_agent *owner = dispatch->table->factories[
				*((char *)first_body + 0x48) * k_havok_response_type_count +
				*((char *)second_body + 0x48)]->create(first, second, dispatch);
			dispatch = island->context->dispatch;
			s_havok_collision_dispatch_table *table = dispatch->table;
			long first_shape = (*(c_havok_shape_type_query **)first)->type();
			long second_shape = (*(c_havok_shape_type_query **)second)->type();
			function_278b60_create create = table->callbacks[first_shape * k_havok_shape_type_count + second_shape];
			s_havok_collision_pair_entry *destination = &island->entries[i];
			destination->resource = create(first, second, dispatch, owner);
			c_havok_pair_agent **resource = &island->entries[i].resource;
			if (*resource && (*resource)->owner)
			{
				hkRigidBody *active_first = first->type == _havok_collidable_kind_rigid_body ? (hkRigidBody *)first->entity : NULL;
				hkRigidBody *active_second = second->type == _havok_collidable_kind_rigid_body ? (hkRigidBody *)second->entity : NULL;
				if ((active_first->m_motion->kind_code() != _havok_motion_kind_keyframed && !active_first->m_fixed) ||
					(active_second->m_motion->kind_code() != _havok_motion_kind_keyframed && !active_second->m_fixed))
				{
					if (island->context->filter()->test1(first, second).m_bool)
						island->entries[i].search_step_count = 0;
					else
						island->entries[i].search_step_count = NONE;
				}
				else
					island->entries[i].search_step_count = NONE;
			}
			else
			{
				*resource = NULL;
				owner->finish();
			}
		}
	}
	for (long i = 0; i < island->item_count; i++)
	{
		if (island->items[i]->kind->type() == _havok_deactivator_kind_shared)
			island->items[i]->update(_havok_deactivator_kind_individual);
	}
}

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
void __cdecl havok_narrow_phase_track(void *island)
{
	g_havok_narrow_phase_island = island;
	g_havok_narrow_phase_start_overflow_bytes = havok_overflow_bytes_used();
}

// Any change in overflow memory use during collision detection, even a decrease, marks the island
// for cleanup by havok_recover_pending_islands.
// @retail 0x278e80
void __cdecl havok_narrow_phase_end_tracking(s_havok_island_overflow_state *island)
{
	g_havok_narrow_phase_island = NULL;
	if (havok_overflow_bytes_used() - g_havok_narrow_phase_start_overflow_bytes)
	{
		island->changed = true;
		g_havok_island_recovery_pending = true;
	}
}

// The same for the joining of two islands, tracking the first island.
// @retail 0x278eb0
void __cdecl havok_island_merge_begin_tracking(void *island)
{
	g_havok_merging_island = island;
	g_havok_island_merge_start_overflow_bytes = havok_overflow_bytes_used();
}

// The islands are joined. A change in the use of overflow memory marks the island as above.
// @retail 0x278ed0
void __cdecl havok_island_merge_end_tracking(s_havok_island_overflow_state *island)
{
	g_havok_merging_island = NULL;
	if (havok_overflow_bytes_used() - g_havok_island_merge_start_overflow_bytes)
	{
		island->changed = true;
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
	s_havok_island_entities **active_islands;
	long active_island_count;
	long unknown10;
	s_havok_island_entities **inactive_islands;
	long inactive_island_count;
};

// The place in a walk over all bodies. A walk starts with group and index NONE and visiting_inactive_islands false. mode is 0
// for the active islands, 1 for the inactive ones and 2 for both; group is the island and index the body.
struct s_havok_island_entity_iterator
{
	byte unknown00;
	bool visiting_inactive_islands;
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
		if (iterator->mode == _havok_island_walk_inactive)
			iterator->visiting_inactive_islands = true;
	}
	else
		iterator->index++;
	if (!iterator->visiting_inactive_islands)
	{
		s_havok_world_islands *groups = iterator->groups;
		while (iterator->group < iterator->groups->active_island_count)
		{
			if (iterator->index < groups->active_islands[iterator->group]->count)
			{
				result = true;
				break;
			}
			iterator->group++;
			iterator->index = 0;
		}
		if (!result)
		{
			iterator->visiting_inactive_islands = true;
			iterator->group = 0;
			iterator->index = 0;
		}
	}
	if (iterator->visiting_inactive_islands &&
		(iterator->mode == _havok_island_walk_all || iterator->mode == _havok_island_walk_inactive))
	{
		s_havok_world_islands *groups = iterator->groups;
		while (iterator->group < iterator->groups->inactive_island_count)
		{
			if (iterator->index < groups->inactive_islands[iterator->group]->count)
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

// Allows a first-contact time search for two rigid bodies if either is fixed or keyframed.
// Otherwise both need components, and only the first object's type matters. A vehicle
// in that position rules out the search.
// @retail 0x278200
bool c_havok_component_listener::test(s_havok_overlap_body *first, s_havok_overlap_body *second)
{
	hkRigidBody *first_body = first->type == _havok_collidable_kind_rigid_body ? (hkRigidBody *)first->entity : NULL;
	hkRigidBody *second_body = second->type == _havok_collidable_kind_rigid_body ? (hkRigidBody *)second->entity : NULL;
	bool result = false;
	if (first_body && second_body)
	{
		if (first_body->m_fixed || second_body->m_fixed ||
			((c_havok_motion_type_query *)first_body->m_motion)->type() == _havok_motion_kind_keyframed ||
			((c_havok_motion_type_query *)second_body->m_motion)->type() == _havok_motion_kind_keyframed)
			result = true;
		else
		{
			long first_component_index = havok_entity_component_index_get((hkEntity *)first_body);
			if (first_component_index != NONE)
			{
				long second_component_index = havok_entity_component_index_get((hkEntity *)second_body);
				if (second_component_index != NONE)
				{
					long first_object = havok_component_get(first_component_index)->object_index;
					// The repeated lookup of the first component matches the original's code. Both vehicle tests
					// below examine the first object.
					long second_object = havok_component_get(first_component_index)->object_index;
					s_object_header_view *first_header = &((s_object_header_view *)g_object_headers->data)[first_object & 0xffff];
					s_object_header_view *second_header = &((s_object_header_view *)g_object_headers->data)[second_object & 0xffff];
					bool neither_is_vehicle = first_header->type != _object_kind_vehicle && second_header->type != _object_kind_vehicle;
					if ((first_header->type == _object_kind_vehicle || second_header->type == _object_kind_vehicle) &&
						first_header->type != second_header->type || neither_is_vehicle)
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
void __cdecl havok_contact_set_mass_scales(void *contact_manager, hkEntity *body_a, hkEntity *body_b, real scale_a, real scale_b);

// The rigid body that a side of a contact belongs to, null when it belongs to something else.
PRIVATE __forceinline hkEntity *havok_contact_get_root_entity(s_havok_contact_body_link *side)
{
	while (side->parent)
		side = side->parent;
	return side->collidable_kind == _havok_collidable_kind_rigid_body ? side->entity : NULL;
}

// Passes accepted rigid body contacts to the receiving component for contact and impact tracking.
// Extreme mass ratios trigger scaling only when both bodies use the contact constraint response
// (type 1) and neither has keyframed or fixed motion.
// @retail 0x277a00
void c_havok_component_listener::on_contact_added(void *event)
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
				((hkRigidBody *)first_body)->m_motion->kind_code() != _havok_motion_kind_keyframed &&
				((hkRigidBody *)first_body)->m_motion->kind_code() != _havok_motion_kind_fixed &&
				((hkRigidBody *)other_body)->m_motion->kind_code() != _havok_motion_kind_keyframed &&
				((hkRigidBody *)other_body)->m_motion->kind_code() != _havok_motion_kind_fixed &&
				havok_mass_ratio_is_extreme(((s_mass_owner *)first_body)->get_body_mass(),
					((s_mass_owner *)other_body)->get_body_mass()))
			{
				havok_contact_compute_mass_scales((s_mass_owner *)first_body, (s_mass_owner *)other_body, &first_scale, &other_scale);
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

// The contacts of a pair were updated: refreshes them in the component of the receiving body
// if that component tracks contacts.
// @retail 0x278100
void c_havok_component_listener::on_contacts_updated(void *event)
{
	s_havok_pair_update_event *update = (s_havok_pair_update_event *)event;
	hkEntity *first_body = havok_contact_get_root_entity(update->body_a);
	hkEntity *second_body = havok_contact_get_root_entity(update->body_b);
	if (first_body && second_body)
	{
		long first_component_index = havok_entity_component_index_get(first_body);
		long second_component_index = havok_entity_component_index_get(second_body);
		long first_body_index = havok_entity_rigid_body_index_get(first_body);
		long second_body_index = havok_entity_rigid_body_index_get(second_body);
		if (update->receiving_entity == first_body)
		{
			s_havok_component *first_component = havok_component_get(first_component_index);
			if (first_component->flags & k_havok_component_tracks_contacts_flag)
				havok_component_refresh_pair_contacts((s_havok_contact_update_event *)update, first_component,
					first_component_index, second_component_index, first_body_index, second_body_index);
		}
		else
		{
			s_havok_component *second_component = havok_component_get(second_component_index);
			if (second_component->flags & k_havok_component_tracks_contacts_flag)
				havok_component_refresh_pair_contacts((s_havok_contact_update_event *)update, second_component,
					second_component_index, first_component_index, second_body_index, first_body_index);
		}
	}
}
