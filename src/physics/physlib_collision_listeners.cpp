// @flags /O2 /Gr /arch:SSE
// What the game does when the physics library reports that contacts change and bodies wake or fall asleep. Start with
// c_physlib_component_listener, which all game objects share. A physics component links each object to its rigid
// bodies. on_contact_added, on_contacts_updated and on_contact_removed keep the component's list of contacts.
// on_entity_activated wakes the object. on_entity_deactivated saves the positions and velocities of the component's
// bodies if the component is still in the world. During a step it also queues the sleeping body until the step ends.
// physlib_release_queued_entities empties that queue.
// The listener's test function helps decide which pairs may need a search for the time of first contact, the moment
// within a physics step when two bodies first touch.
// c_physlib_island_listener follows islands, groups of bodies that wake and sleep together. A collision agent
// finds contacts for one pair. The listener releases the agents of pairs with a fixed body when an island
// falls asleep and tries to rebuild them when it wakes.
// c_physlib_overlap_listener clears a component's mark when a body leaves one of the volumes around the world.
// The rest stands alone:
// physlib_entity_can_sweep stops the sweep test, which covers the space a body crosses during a step,
// for riders of moving platforms.
// physlib_contact_is_face_on compares a contact's direction with that of a level surface.
// The tracking functions mark islands that change the use of overflow memory, which physics borrows
// when its own pool runs short.
// physlib_island_entity_iterator_next walks the bodies of active islands, inactive islands or both.
#include "layout_checks.h"
#include "physlib_contact_response.h"
#include "physlib_shape_type_names.h"
#include "physlib_motion_kinds.h"
#include "object_kinds.h"
#include "object_datum.h"
#include "physlib_matrix_compare.h"
#include "physlib_shuffle_orders.h"
#include "base_definitions.h"
#include "physlib_body_mass.h"
#include "globals.h"
#include "boundary_overlap_listener.h"
#include "physlib_sized_reference.h"
#include "physlib_components.h"
#include "object_carrier_list.h"
#include "slot_handler.h"
#include <xmmintrin.h>
#include <math.h>
#include "physlib_collision_listeners.h"
#include "physlib_world_body_access.h"
#include "physlib_component_listener.h"
#include "simulation_entity_create.h"
#include "impacts.h"
#include "physlib_overflow_usage.h"
#include "physlib_contact_mass_scaling.h"
#include "physlib_contact_creation.h"
#include "physlib_motion_deactivator.h"
#include "physlib_query_transform.h"
#include "physlib_body_motion_entity.h"
#include "physlib_contact_constraint_sizes.h"
#include "physlib_dispatcher_views.h"
#include "physlib_shared_deactivator.h"

// The smallest absolute cosine that counts as face on. The normals can be within about 55 degrees of either
// parallel or opposite directions.
#define k_physlib_face_on_min_normal_dot 0.577

// Destroys a listener for bodies that wake or fall asleep. It owns nothing, so there is nothing to release.
// @retail 0x2777d0 deleting
c_physlib_entity_activity_listener::~c_physlib_entity_activity_listener()
{
}

// @retail 0x277800 deleting c_physlib_world_removal_listener
// @retail 0x2777f0 destructor c_physlib_world_removal_listener

// Destroys an island listener, which owns nothing either.
// @retail 0x278b40 deleting
c_physlib_island_listener::~c_physlib_island_listener()
{
}

// Reports that a contact between two bodies has ended. The world's listeners get it first, then those of
// each body that has any. receiving_entity is null for the world and otherwise the body whose listeners are called.
// The event starts with s_physlib_contact_removed_payload. The game reads the ID as a signed short.
struct s_physlib_contact_removal_event
{
	short contact_id;
	word unused;
	c_physlib_contact_manager_view *contact_manager;
	c_physlib_entity_view *entity_a;
	c_physlib_entity_view *entity_b;
	c_physlib_entity_view *receiving_entity;
};
CHECK_OFFSET(s_physlib_contact_removal_event, entity_a, 0x8);
CHECK_OFFSET(s_physlib_contact_removal_event, receiving_entity, 0x10);

// Removes an ended contact from the receiving body's component. Nothing happens unless the component tracks
// contacts and lists one with the same ID and the same two bodies.
// The tracking flag is read as a byte to match the original's code.
// @retail 0x278030
void c_physlib_component_listener::on_contact_removed(void *event)
{
	s_physlib_contact_removal_event *removal = (s_physlib_contact_removal_event *)event;
	c_physlib_entity_view *body_a = removal->entity_a;
	c_physlib_entity_view *body_b = removal->entity_b;
	long component_index_a = physlib_entity_property_get(body_a, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	long component_index_b = physlib_entity_property_get(body_b, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	if (removal->receiving_entity == body_a)
	{
		s_physlib_component *component_a = physlib_component_get(component_index_a);
		if (*(byte *)&component_a->flags & k_physlib_component_tracks_contacts_flag)
			physlib_contact_remove_by_id(body_a, body_b, component_a, &removal->contact_id);
	}
	else
	{
		s_physlib_component *component_b = physlib_component_get(component_index_b);
		if (*(byte *)&component_b->flags & k_physlib_component_tracks_contacts_flag)
			physlib_contact_remove_by_id(body_b, body_a, component_b, &removal->contact_id);
	}
}

// @retail 0x277890 deleting c_physlib_component_listener

// Returns true if the target listener allows a search for the time of first contact between the two bodies.
// @retail 0x277820
c_physlib_boolean c_physlib_pair_filter_callback::test(void *first, void *second)
{
	c_physlib_boolean result;
	result.m_bool = target->test(first, second);
	return result;
}

// The component listener's queue of bodies that fell asleep during the step. It holds a reference to each.
// The listener's two virtual table pointers come first. The high bit of capacity_and_flags marks storage that
// the queue does not own. last_released_index is NONE until the first reference is released.
struct s_physlib_entity_release_queue
{
	byte listener_tables[8];
	c_physlib_reference_counted **data;
	long count;
	long capacity_and_flags;
	long last_released_index;
};

// Drops the references to the bodies of the queue that were not released yet, and empties the queue.
// @retail 0x278300
void physlib_release_queued_entities(s_physlib_entity_release_queue *queue)
{
	while (queue->last_released_index + 1 < queue->count)
	{
		queue->last_released_index++;
		physlib_reference_remove(queue->data[queue->last_released_index]);
	}
	queue->last_released_index = NONE;
	queue->count = 0;
}

// Starts with an empty queue of sleeping bodies. The listener is also the target of its own pair filter.
// @retail 0x277840
c_physlib_component_listener::c_physlib_component_listener()
{
	pair_filter.target = (c_physlib_pair_test_target *)this;
	index = NONE;
	active = false;
	physlib_release_queued_entities((s_physlib_entity_release_queue *)this);
}

// Wakes the game object of a body that wakes, together with its parents. An object that is awake already is left alone.
// Then tries to link the component's joints to impacts, the records that give contacts their sounds and effects.
// Only joints without an impact are tried, and only if the component uses a physics model and has an active body.
// Waking and insertion clear k_physlib_component_cleared_on_wake_flag. What sets it is unknown.
// @retail 0x277990
void c_physlib_component_listener::on_entity_activated(c_physlib_entity_view *entity)
{
	long component_index = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	if (component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(component_index);
		component->flags &= ~k_physlib_component_cleared_on_wake_flag;
		object_wake_with_parents(component->object_index);
		impact_bind_joints(component_index);
	}
}

// Returns the body's component index or 0 if absent. The property search is written out
// separately from physlib_entity_property_get to match the original's code.
__forceinline long physlib_entity_lookup_component(c_physlib_entity_view const *entity)
{
	long count = entity->m_property_count;
	for (long i = 0; i < count; i++)
	{
		if (entity->m_properties[i].key == PHYSLIB_PROPERTY_COMPONENT_INDEX)
			return entity->m_properties[i].value.m_data;
	}
	return 0;
}

// Saves the position and velocities of every body in the sleeping body's component if it is in the world.
// This also happens outside a physics step. During a step, the listener holds a reference to each body
// that falls asleep until the step ends.
// @retail 0x2778e0
void c_physlib_component_listener::on_entity_deactivated(c_physlib_entity_view *entity)
{
	if (active)
	{
		// The queue retains and releases bodies through the signed reference count.
		// c_physlib_entity_view names the same field reference_count but declares it unsigned.
		((c_physlib_reference_counted *)entity)->reference_count++;
		buffer.append((long)entity);
	}
	long component_index = physlib_entity_lookup_component(entity);
	if (component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(component_index);
		if ((bool)component->is_in_world)
		{
			for (long rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
				physlib_component_rigid_body_state_update(rigid_body_index, component);
		}
	}
}

// Returns true if the body may sweep, that is, test the space it crosses in one physics step.
// The answer is false if the object is marked as carried in this tick or the last one and the platform it names
// is still in g_object_carrier_list. The test does not check whether the platform is moving.
// @retail 0x279670
bool __cdecl physlib_entity_can_sweep(c_physlib_entity_view *entity)
{
	long component_index = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	bool result = true;
	if (component_index != NONE)
	{
		long object_index = physlib_component_get(component_index)->object_index;
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		if ((bool)object->was_carried_by_platform || (bool)object->carried_by_platform)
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

// Reports that a body has left one of the boundary volumes, which surround the physics world.
struct s_physlib_overlap_removal_event
{
	long source_volume; // The volume sends its own address before the departing body.
	s_physlib_overlap_body *body;
};

// Removes this listener from the world's list and releases the world's reference to it during destruction.
// @retail 0x278ae0
void c_physlib_overlap_listener::physlib_on_world_destroyed(void *destroyed_world)
{
	world_listener_list->detach(static_cast<c_physlib_world_removal_listener *>(this));
	physlib_reference_remove(this);
}

// Clears the component's outside flag when a rigid body leaves a boundary volume.
// physlib_boundary_on_overlap sets the flag when the body enters the volume.
// @retail 0x278a70
void c_physlib_overlap_listener::physlib_boundary_on_overlap_end(s_physlib_overlap_removal_event *event)
{
	if (event->body->type == _physlib_collidable_kind_rigid_body)
	{
		c_physlib_entity_view *entity = event->body->entity;
		if (entity)
		{
			long component_index = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
			if (component_index != NONE)
			{
				s_physlib_component *component = physlib_component_get(component_index);
				component->remaining_flags &= ~k_physlib_component_outside_world_flag;
			}
		}
	}
}

// One view for the two objects that serve a pair: the agent, which finds its contacts, and the contact manager,
// which reports or ignores them. The agent's owner points to the contact manager.
// Only the agent receives release (slot 5). Only the manager receives finish (slot 4).
// The other slots name the agent's operation first and the manager's second.
class c_physlib_pair_agent
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_penetrations_or_add_slot() {}
	virtual void unused_closest_points_or_remove_slot() {}
	virtual void unused_cast_or_processed_slot() {}
	virtual void finish() {}
	virtual void release() {}
	long size_and_reference_count;
	c_physlib_pair_agent *owner;
};

// A deactivator tests whether a body can sleep. The kind selects the shared or per-body tests.
class c_physlib_deactivator_kind
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual void unused_strict_sleep_test_slot() {}
	virtual void unused_relaxed_sleep_test_slot() {}
	virtual long type() { return 0; }
};

// Each endpoint starts at the sweep box index inside its body. The original subtracts
// that offset unconditionally. A base-to-derived pointer cast adds a null check.
#define PHYSLIB_OVERLAP_BODY(endpoint) \
	((s_physlib_overlap_body *)((byte *)(endpoint) - (long)offsetof(s_physlib_overlap_body, sweep_box_index)))

// The listener view of s_physlib_island_agent_entry can release and replace the agent.
struct s_physlib_collision_pair_entry
{
	s_physlib_overlap_pair_endpoint *first;
	s_physlib_overlap_pair_endpoint *second;
	c_physlib_pair_agent *agent;
	long search_step;
};

// The parts of an island that its listener needs: the bodies, their pairs and the world. The two counts can differ.
// A pair is two bodies whose bounds overlap. Its search_step sets the tolerance for the initial contact test.
// Zero uses the base tolerance. A failed test advances the step by one and starts the search for the time
// of first contact at a lower signed separation tolerance.
// NONE turns the search off for the pair.
struct s_physlib_island_collision_view
{
	byte unknown00[0x20];
	c_physlib_collision_world_view *world;
	byte unknown24[0x3c - 0x24];
	c_physlib_entity_deactivator_view **bodies;
	long body_count;
	byte unknown44[0x68 - 0x44];
	s_physlib_collision_pair_entry *pairs;
	long pair_count;
};
CHECK_OFFSET(s_physlib_island_collision_view, bodies, 0x3c);
CHECK_OFFSET(s_physlib_island_collision_view, pairs, 0x68);

// Returns the rigid body for one side of the pair, or null for other kinds of collidable.
// The island stores a pointer into the body at its sweep box index.
__forceinline c_physlib_rigid_body_view *physlib_pair_get_rigid_body(s_physlib_overlap_pair_endpoint *pair_endpoint)
{
	s_physlib_overlap_body *body = PHYSLIB_OVERLAP_BODY(pair_endpoint);
	return body->type == _physlib_collidable_kind_rigid_body ? (c_physlib_rigid_body_view *)body->entity : NULL;
}

// Releases collision agents for pairs involving a fixed body when the island falls asleep.
// Bodies with individual deactivators switch to the shared one.
// on_island_activated tries to restore the agents when the island wakes.
// @retail 0x278da0
void c_physlib_island_listener::on_island_deactivated(s_physlib_island_collision_view *island)
{
	for (long i = 0; i < island->pair_count; i++)
	{
		if (physlib_pair_get_rigid_body(island->pairs[i].first)->m_fixed ||
			physlib_pair_get_rigid_body(island->pairs[i].second)->m_fixed)
		{
			c_physlib_pair_agent *agent = island->pairs[i].agent;
			if (agent)
			{
				c_physlib_pair_agent *contact_manager = agent->owner;
				agent->release();
				contact_manager->finish();
			}
			island->pairs[i].agent = NULL;
		}
	}

	for (long i = 0; i < island->body_count; i++)
	{
		if (island->bodies[i]->deactivator_for_kind_query->type() == k_physlib_motion_deactivator_kind)
			island->bodies[i]->select_deactivator(c_physlib_shared_deactivator::_physlib_deactivator_kind_shared);
	}
}

// One view for two different filters that answer for a pair of bodies. Each object supports only its own method.
// allows_collision belongs to the world's collision filter and occupies its pair_object_filter slot.
// allows_first_contact_search belongs to the separate c_physlib_pair_filter_callback, after its destructor.
class c_physlib_body_pair_filter
{
public:
	virtual c_physlib_boolean allows_collision(s_physlib_overlap_body *first, s_physlib_overlap_body *second) { return c_physlib_boolean(); }
	virtual c_physlib_boolean allows_first_contact_search(s_physlib_overlap_body *first, s_physlib_overlap_body *second) { return c_physlib_boolean(); }
};

// The world's collision filter. The part that answers for a pair of bodies follows its reference header.
struct s_physlib_pair_filter_view
{
	byte reference_header[8];
	byte body_pair_filter[4];
};

struct s_physlib_agent_dispatcher;

// Supplies the contact manager for a pair of bodies. Pairs that ignore contacts share a manager that sends no reports.
class c_physlib_contact_manager_factory
{
public:
	virtual void unused_destructor_slot() {}
	virtual c_physlib_pair_agent *create(s_physlib_overlap_body *first, s_physlib_overlap_body *second,
		s_physlib_agent_dispatcher *dispatch) { return NULL; }
};

typedef c_physlib_pair_agent *(__cdecl *t_physlib_collision_agent_factory)(s_physlib_overlap_body *,
	s_physlib_overlap_body *, s_physlib_agent_dispatcher *, c_physlib_pair_agent *);

// The two bodies' collision response types select a contact manager factory (8 by 8).
// Their shape types select the collision agent factory (32 by 32).
struct s_physlib_collision_dispatch_table
{
	byte dispatcher_base[k_dispatch_base_bytes];
	c_physlib_contact_manager_factory *factories[k_dispatch_response_count * k_dispatch_response_count];
	unsigned long type_masks[k_dispatch_shape_count];
	t_physlib_collision_agent_factory callbacks[k_dispatch_shape_count * k_dispatch_shape_count];
};
CHECK_OFFSET(s_physlib_collision_dispatch_table, callbacks, k_dispatch_handler_offset);

struct s_physlib_agent_dispatcher
{
	s_physlib_collision_dispatch_table *table;
};

// A shape, asked only for its type. The slots before type keep its place in the virtual function table.
class c_physlib_shape_type_query
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual long type() { return 0; }
};

// One side of a contact: its shape and where that shape is in the world.
struct s_physlib_contact_shape
{
	c_physlib_shape_type_query *shape;
	long key;
	s_physlib_query_placement *placement;
};

// The contact that physlib_contact_is_face_on tests. position_and_normal points to two vectors, the contact's
// position and its normal. Only the normal is read, for comparison with that of the surface.
// Reading the contact as two vectors keeps the store of the transformed normal in the original's code.
struct s_physlib_contact_alignment_test
{
	short contact_id;
	word unused;
	c_physlib_contact_manager_view *contact_manager;
	s_physlib_contact_shape *first;
	s_physlib_contact_shape *second;
	c_physlib_entity_view *receiving_entity;
	__m128 *position_and_normal;
};
CHECK_OFFSET(s_physlib_contact_alignment_test, position_and_normal, 0x14);

// The corners of a surface follow the fields that every surface shape starts with.
struct s_physlib_surface_plane_vertices
{
	byte surface_header[0x20];
	__m128 points[k_physlib_triangle_corner_count];
};

// Returns true if neither shape is a surface or the contact faces the first surface in the pair.
// A surface is a collision polygon of the level.
// The point transform adds its translation to the cross product of the surface edges before normalization.
// The contact passes unless the absolute dot product of the resulting normal and the contact normal
// is below 0.577.
// @retail 0x2792c0
bool physlib_contact_is_face_on(s_physlib_contact_alignment_test *context)
{
	bool first_is_surface = context->first->shape->type() == _physlib_shape_type_surface;
	bool second_is_surface = context->second->shape->type() == _physlib_shape_type_surface;
	bool result = true;
	if (first_is_surface || second_is_surface)
	{
		s_physlib_contact_shape *surface_side = first_is_surface ? context->first : context->second;
		// The first three vertices of the surface polygon define its plane.
		s_physlib_surface_plane_vertices *vertices = (s_physlib_surface_plane_vertices *)surface_side->shape;
		__m128 edge0 = _mm_sub_ps(vertices->points[1], vertices->points[0]);
		__m128 edge1 = _mm_sub_ps(vertices->points[2], vertices->points[0]);
		__m128 second_products = _mm_mul_ps(_mm_shuffle_ps(edge0, edge0, k_shuffle_zxy),
			_mm_shuffle_ps(edge1, edge1, k_shuffle_yzx));
		__m128 first_products = _mm_mul_ps(_mm_shuffle_ps(edge0, edge0, k_shuffle_yzx),
			_mm_shuffle_ps(edge1, edge1, k_shuffle_zxy));
		c_transformed_point normal;
		normal.value = _mm_sub_ps(first_products, second_products);
		normal.transform(&surface_side->placement->transform, &normal.value);
		__m128 squares = _mm_mul_ps(normal.value, normal.value);
		__m128 length_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
			_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares));
		// One Newton step refines the reciprocal length used to normalize the plane normal.
		__m128 inverse_length_estimate = _mm_rsqrt_ss(length_squared);
		__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f),
			_mm_mul_ss(_mm_mul_ss(length_squared, inverse_length_estimate), inverse_length_estimate));
		__m128 inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse_length_estimate), correction);
		normal.value = _mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, k_physlib_splat_x), normal.value);
		__m128 product = _mm_mul_ps(normal.value, context->position_and_normal[1]);
		__m128 dot = _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
			_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product));
		real normal_dot;
		_mm_store_ss(&normal_dot, dot);
		if (k_physlib_face_on_min_normal_dot > fabs(normal_dot))
			result = false;
		else
			result = true;
	}
	return result;
}

// Tries to rebuild missing collision agents for allowed pairs when the island wakes.
// Replaces shared deactivators with individual ones. The pair filter can enable a search for the
// time of first contact only if at least one body is neither fixed nor keyframed (driven by a prescribed motion).
// @retail 0x278b60
void c_physlib_island_listener::on_island_activated(s_physlib_island_collision_view *island)
{
	for (long i = 0; i < island->pair_count; i++)
	{
		s_physlib_collision_pair_entry *entry = &island->pairs[i];
		if (!entry->agent)
		{
			s_physlib_overlap_body *first = PHYSLIB_OVERLAP_BODY(entry->first);
			s_physlib_overlap_body *second = PHYSLIB_OVERLAP_BODY(island->pairs[i].second);
			c_physlib_rigid_body_view *first_body = first->type == _physlib_collidable_kind_rigid_body ? (c_physlib_rigid_body_view *)first->entity : NULL;
			c_physlib_rigid_body_view *second_body = second->type == _physlib_collidable_kind_rigid_body ? (c_physlib_rigid_body_view *)second->entity : NULL;
			c_physlib_collision_world_view *world = island->world;
			// The world's collision filter, if there is one, can veto the pair. Its approval is no promise: the pair
			// stays without an agent below if the new one comes back missing or has no contact manager.
			if (world->filter_object &&
				!((c_physlib_body_pair_filter *)world->filter_object->body_pair_filter)->
					allows_collision(first, second).m_bool)
			{
				island->pairs[i].agent = NULL;
				continue;
			}
			s_physlib_agent_dispatcher *dispatch = island->world->collision_input;
			// response_type selects the collision response. The factory lookup reads each byte
			// as a signed char. on_contact_added compares the unsigned byte directly.
			c_physlib_pair_agent *owner = dispatch->table->factories[
				*(char *)&((c_physlib_rigid_body *)first_body)->response_type * k_dispatch_response_count +
				*(char *)&((c_physlib_rigid_body *)second_body)->response_type]->create(first, second, dispatch);
			dispatch = island->world->collision_input;
			s_physlib_collision_dispatch_table *table = dispatch->table;
			// The overlap body stores the shape address as a long. The dispatcher needs its virtual type query.
			long first_shape = ((c_physlib_shape_type_query *)first->shape)->type();
			long second_shape = ((c_physlib_shape_type_query *)second->shape)->type();
			t_physlib_collision_agent_factory create = table->callbacks[first_shape * k_dispatch_shape_count + second_shape];
			s_physlib_collision_pair_entry *destination = &island->pairs[i];
			destination->agent = create(first, second, dispatch, owner);
			c_physlib_pair_agent **agent_slot = &island->pairs[i].agent;

			// Only an agent with a contact manager stays and can start the search for the time of first contact.
			if (*agent_slot && (*agent_slot)->owner)
			{
				// The original looks up both bodies again after creating the agent.
				c_physlib_rigid_body_view *first_body_again = first->type == _physlib_collidable_kind_rigid_body ? (c_physlib_rigid_body_view *)first->entity : NULL;
				c_physlib_rigid_body_view *second_body_again = second->type == _physlib_collidable_kind_rigid_body ? (c_physlib_rigid_body_view *)second->entity : NULL;
				if ((first_body_again->m_motion->kind_code() != _physlib_motion_kind_keyframed && !first_body_again->m_fixed) ||
					(second_body_again->m_motion->kind_code() != _physlib_motion_kind_keyframed && !second_body_again->m_fixed))
				{
					if (island->world->first_contact_filter()->allows_first_contact_search(first, second).m_bool)
						island->pairs[i].search_step = 0;
					else
						island->pairs[i].search_step = NONE;
				}
				else
					island->pairs[i].search_step = NONE;
			}
			else
			{
				*agent_slot = NULL;
				owner->finish();
			}
		}
	}

	for (long i = 0; i < island->body_count; i++)
	{
		if (island->bodies[i]->deactivator_for_kind_query->type() == c_physlib_shared_deactivator::_physlib_deactivator_kind_shared)
			island->bodies[i]->select_deactivator(k_physlib_motion_deactivator_kind);
	}
}

// The tracking functions below remember the island they are called for and the overflow memory in use at the start.
// Nothing reads the two islands.
void *g_physlib_collision_detection_island;
void *g_physlib_merging_island;
long g_physlib_collision_detection_start_overflow_bytes;
long g_physlib_island_merge_start_overflow_bytes;
bool g_physlib_island_recovery_pending;

// The mark that asks physlib_recover_pending_islands to clean up an island. A change in the use of overflow memory
// sets it. Recovery gives selected client copies fixed motion. It detaches other selected objects from physics
// and requests their deletion.
struct s_physlib_island_overflow_state
{
	byte unknown00[0xae];
	bool needs_overflow_recovery;
};

// Remembers the island whose collisions are found next and how much overflow memory is in use before that.
// @retail 0x278e60
void __cdecl physlib_collision_detection_begin_tracking(void *island)
{
	g_physlib_collision_detection_island = island;
	g_physlib_collision_detection_start_overflow_bytes = physlib_overflow_bytes_used();
}

// Ends collision detection tracking and marks the island for cleanup by physlib_recover_pending_islands
// if overflow memory use changes. Even a decrease counts.
// @retail 0x278e80
void __cdecl physlib_collision_detection_end_tracking(s_physlib_island_overflow_state *island)
{
	g_physlib_collision_detection_island = NULL;
	if (physlib_overflow_bytes_used() - g_physlib_collision_detection_start_overflow_bytes)
	{
		island->needs_overflow_recovery = true;
		g_physlib_island_recovery_pending = true;
	}
}

// Records the first island and the amount of overflow memory in use before two islands merge.
// @retail 0x278eb0
void __cdecl physlib_island_merge_begin_tracking(void *island)
{
	g_physlib_merging_island = island;
	g_physlib_island_merge_start_overflow_bytes = physlib_overflow_bytes_used();
}

// Ends merge tracking and marks the island for recovery if overflow memory use changed.
// @retail 0x278ed0
void __cdecl physlib_island_merge_end_tracking(s_physlib_island_overflow_state *island)
{
	g_physlib_merging_island = NULL;
	if (physlib_overflow_bytes_used() - g_physlib_island_merge_start_overflow_bytes)
	{
		island->needs_overflow_recovery = true;
		g_physlib_island_recovery_pending = true;
	}
}

// Advances to the next body and returns true if the iterator now identifies a body.
// Skips empty islands and returns false at the end of the walk.
// @retail 0x2797a0
bool physlib_island_entity_iterator_next(s_physlib_island_entity_iterator *iterator)
{
	bool result = false;
	if (iterator->island_index == NONE)
	{
		iterator->island_index = 0;
		iterator->body_index = 0;
		if (iterator->mode == _physlib_island_walk_inactive)
			iterator->visiting_inactive_islands = true;
	}
	else
		iterator->body_index++;
	if (!iterator->visiting_inactive_islands)
	{
		s_physlib_world_islands *world = iterator->world;
		while (iterator->island_index < iterator->world->active_island_count)
		{
			if (iterator->body_index < world->active_islands[iterator->island_index]->count)
			{
				result = true;
				break;
			}
			iterator->island_index++;
			iterator->body_index = 0;
		}
		if (!result)
		{
			iterator->visiting_inactive_islands = true;
			iterator->island_index = 0;
			iterator->body_index = 0;
		}
	}
	if (iterator->visiting_inactive_islands &&
		(iterator->mode == _physlib_island_walk_all || iterator->mode == _physlib_island_walk_inactive))
	{
		s_physlib_world_islands *world = iterator->world;
		while (iterator->island_index < iterator->world->inactive_island_count)
		{
			if (iterator->body_index < world->inactive_islands[iterator->island_index]->count)
			{
				result = true;
				break;
			}
			iterator->island_index++;
			iterator->body_index = 0;
		}
	}
	return result;
}

// Returns true if the listener allows a search for the time of first contact between two rigid bodies.
// One fixed or keyframed body suffices. Otherwise neither component index may be NONE
// (a missing property gives zero, which passes), and the first object must not be a vehicle.
// The original looks at the first object twice and never at the second, so a vehicle in second place passes.
// @retail 0x278200
bool c_physlib_component_listener::test(s_physlib_overlap_body *first, s_physlib_overlap_body *second)
{
	c_physlib_rigid_body_view *first_body = first->type == _physlib_collidable_kind_rigid_body ?
		(c_physlib_rigid_body_view *)first->entity : NULL;
	c_physlib_rigid_body_view *second_body = second->type == _physlib_collidable_kind_rigid_body ?
		(c_physlib_rigid_body_view *)second->entity : NULL;
	bool result = false;
	if (first_body && second_body)
	{
		if (first_body->m_fixed || second_body->m_fixed ||
			first_body->m_motion->kind_code() == _physlib_motion_kind_keyframed ||
			second_body->m_motion->kind_code() == _physlib_motion_kind_keyframed)
			result = true;
		else
		{
			long first_component_index = physlib_entity_component_index_get((c_physlib_entity_view *)first_body);
			if (first_component_index != NONE)
			{
				long second_component_index = physlib_entity_component_index_get((c_physlib_entity_view *)second_body);
				if (second_component_index != NONE)
				{
					long first_object = physlib_component_get(first_component_index)->object_index;
					// The repeated lookup of the first component matches the original's code. The two kinds below
					// are therefore always equal, and the test comes down to whether the first object is a vehicle.
					long first_object_again = physlib_component_get(first_component_index)->object_index;
					s_object_header_view *first_header = &((s_object_header_view *)g_object_headers->data)
						[first_object & k_record_pool_index_mask];
					s_object_header_view *first_header_again = &((s_object_header_view *)g_object_headers->data)
						[first_object_again & k_record_pool_index_mask];
					bool first_is_not_vehicle = first_header->type != _object_kind_vehicle && first_header_again->type != _object_kind_vehicle;
					if ((first_header->type == _object_kind_vehicle || first_header_again->type == _object_kind_vehicle) &&
						first_header->type != first_header_again->type || first_is_not_vehicle)
						result = true;
					else
						result = false;
				}
			}
		}
	}
	return result;
}

// Reports a new contact. All listeners share the event, and any of them can set rejected.
// The simple contact manager leaves rejected unset, as in the original.
struct s_physlib_contact_added_event
{
	short contact_id;
	word unused;
	c_physlib_contact_manager_view *contact_manager;
	s_physlib_contact_body_link *body_a;
	s_physlib_contact_body_link *body_b;
	c_physlib_entity_view *receiving_entity;
	s_physlib_solver_contact_point *point;
	s_physlib_contact_property *properties;
	float closing_speed;
	long rejected;
};
CHECK_OFFSET(s_physlib_contact_added_event, point, 0x14);
CHECK_OFFSET(s_physlib_contact_added_event, rejected, 0x20);

void __cdecl physlib_contact_set_mass_scales(void *contact_manager, c_physlib_entity_view *body_a, c_physlib_entity_view *body_b, real scale_a, real scale_b);

// Follows the shape's parent links and returns the rigid body at the root, or null if the root is not a rigid body.
PRIVATE __forceinline c_physlib_entity_view *physlib_contact_get_root_entity(s_physlib_contact_body_link *side)
{
	while (side->parent)
		side = side->parent;
	return side->collidable_kind == _physlib_collidable_kind_rigid_body ? side->entity : NULL;
}

// Tries to record a new contact in the receiving body's component and link it to an impact if both sides belong
// to rigid bodies. Recording requires contact tracking and no boundary exit recorded.
// A biped can make room in a full list by dropping its least upward-facing contact.
// A contact that a listener has already rejected is ignored. A later listener can still reject it.
// If the masses differ extremely, the contact is also asked to scale inverse mass and inverse inertia.
// That takes two bodies that are neither fixed nor keyframed and both respond with a contact constraint.
// Only the first body's scale can decrease. Both can stay at one. A contact takes only one modifier, either
// mass scales or a surface velocity bias, and keeps the one it already has.
// @retail 0x277a00
void c_physlib_component_listener::on_contact_added(void *event)
{
	s_physlib_contact_added_event *added = (s_physlib_contact_added_event *)event;
	if (added->rejected != _contact_event_rejected)
	{
		c_physlib_entity_view *first_body = physlib_contact_get_root_entity(added->body_a);
		c_physlib_entity_view *second_body = physlib_contact_get_root_entity(added->body_b);
		if (first_body && second_body)
		{
			real first_scale = 1.0f;
			real second_scale = 1.0f;
			// The rigid body supplies the material and motion. The mass queries use the motion's inverse mass.
			if (((c_physlib_rigid_body *)first_body)->response_type == _contact_response_constraint &&
				((c_physlib_rigid_body *)second_body)->response_type == _contact_response_constraint &&
				((c_physlib_rigid_body_view *)first_body)->m_motion->kind_code() != _physlib_motion_kind_keyframed &&
				((c_physlib_rigid_body_view *)first_body)->m_motion->kind_code() != _physlib_motion_kind_fixed &&
				((c_physlib_rigid_body_view *)second_body)->m_motion->kind_code() != _physlib_motion_kind_keyframed &&
				((c_physlib_rigid_body_view *)second_body)->m_motion->kind_code() != _physlib_motion_kind_fixed &&
				physlib_mass_ratio_is_extreme(((s_body_mass_view *)first_body)->get_body_mass(),
					((s_body_mass_view *)second_body)->get_body_mass()))
			{
				physlib_contact_compute_mass_scales((s_body_mass_view *)first_body, (s_body_mass_view *)second_body, &first_scale, &second_scale);
				physlib_contact_set_mass_scales(added->contact_manager, first_body, second_body, first_scale, second_scale);
			}

			// The recorder takes the receiving side first. Its flag is true if that side is the contact's second body.
			// Both material views begin with a shape pointer.
			if (added->receiving_entity == first_body)
				physlib_component_record_contact_and_impact(this, false, first_scale, added->contact_manager, added->contact_id,
					(s_physlib_material_body *)added->body_a, (s_physlib_material_body *)added->body_b,
					first_body, second_body, &added->body_b->shape);
			else
				physlib_component_record_contact_and_impact(this, true, second_scale, added->contact_manager, added->contact_id,
					(s_physlib_material_body *)added->body_b, (s_physlib_material_body *)added->body_a,
					second_body, first_body, &added->body_a->shape);
		}
	}
}

// Updates the receiving component's stored contacts when the physics library reports new geometry for a pair of bodies.
// Nothing happens unless the component tracks contacts. Only a contact with the ID of a reported point and the
// same two bodies changes. Both sides must belong to rigid bodies, and the update also needs the event's
// first side to be a rigid body itself, not a child shape of one.
// @retail 0x278100
void c_physlib_component_listener::on_contacts_updated(void *event)
{
	s_physlib_contact_update_event *update = (s_physlib_contact_update_event *)event;
	c_physlib_entity_view *first_body = physlib_contact_get_root_entity(update->body_a);
	c_physlib_entity_view *second_body = physlib_contact_get_root_entity(update->body_b);
	if (first_body && second_body)
	{
		long first_component_index = physlib_entity_component_index_get(first_body);
		long second_component_index = physlib_entity_component_index_get(second_body);
		long first_body_index = physlib_entity_rigid_body_index_get(first_body);
		long second_body_index = physlib_entity_rigid_body_index_get(second_body);
		if (update->receiving_entity == first_body)
		{
			s_physlib_component *first_component = physlib_component_get(first_component_index);
			if (first_component->flags & k_physlib_component_tracks_contacts_flag)
				physlib_component_refresh_pair_contacts(update, first_component,
					first_component_index, second_component_index, first_body_index, second_body_index);
		}
		else
		{
			s_physlib_component *second_component = physlib_component_get(second_component_index);
			if (second_component->flags & k_physlib_component_tracks_contacts_flag)
				physlib_component_refresh_pair_contacts(update, second_component,
					second_component_index, first_component_index, second_body_index, first_body_index);
		}
	}
}
