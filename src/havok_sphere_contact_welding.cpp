// @flags /O2 /GL- /GX
// The sphere welder filters triangle contacts in a wrapped collection. It keeps face hits
// and discards shallow edge or vertex hits already covered by a closer or equally close contact.
// Other shapes report their contacts directly. The welder keeps a collision agent for each nearby
// part to test it against the sphere. Parts rejected by the filter share one empty agent.
// Start with havok_sphere_welder_update_contacts at the end. It makes three passes.
// The first tests the sphere against nearby triangles that pass the collision filter.
// The second visits hits in order of increasing signed separation. It drops shallow edge or vertex
// hits covered by a closer or equally close contact. The third reports the remaining hits
// and gives back the IDs of the others.
// The fourth coordinate of each hit point holds the signed gap, negative for penetration.
// The types above it are views of the bodies, shapes, agents and settings that it reads.
#include "havok_shuffle_orders.h"
#include "havok_closest_hit_collector.h"
#include "havok_triangle_contact_stack.h"
#include "havok_weld_shape_arrays.h"
#include "havok_shape_type_names.h"
#include "havok_bounded_pair_agent.h"
#include "havok_growable_array.h"
#include "havok_agent_queries.h"
#include "havok_transform_agent.h"
#include <xmmintrin.h>
#include "havok_sphere_contact_welding.h"
#include "havok_sphere_triangle_creation.h"
#include "havok_empty_agent_singleton.h"

#define k_havok_sphere_weld_deep_separation -0.1f

// The agent of a sphere and a collection of shapes. It keeps an agent for each part near the sphere.
class c_havok_sphere_welder : public c_havok_bounded_pair_agent
{
public:
	c_havok_sphere_welder(long contact_manager) : c_havok_bounded_pair_agent(contact_manager) {}

#if GAME_BUILD
	// These methods test the sphere against the wrapped tree, update contacts and apply filter changes.
	// Each query views the same agent through its own interface.
	// The agent keeps the original body order.
	// The PC version routes queries through the virtual table, as in the original table at 0x412fb0.
	// The base supplies cleanup and is_swapped in slots five and six after the destructor.
	virtual void get_penetrations(void const *sphere_body, void const *wrapper_body,
		void const *input, void *collector)
	{
		((c_havok_tree_penetration_query *)this)->havok_welder_agent_penetrations(
			sphere_body, wrapper_body, input, collector);
	}
	virtual void get_closest_points(void const *sphere_body, void const *wrapper_body,
		void const *input, void *collector)
	{
		((c_havok_tree_closest_points *)this)->havok_welder_agent_closest_points(
			sphere_body, wrapper_body, input, collector);
	}
	virtual void linear_cast(void const *sphere_body, void const *wrapper_body,
		void const *input, void *collector, void *start_collector)
	{
		((c_havok_tree_linear_cast *)this)->havok_welder_agent_linear_cast(
			sphere_body, wrapper_body, input, collector, start_collector);
	}
	virtual void process_collision(void const *sphere_body, void const *wrapper_body,
		void const *input, s_havok_collision_output *output)
	{
		((c_havok_sphere_contact_welder *)this)->havok_sphere_welder_update_contacts(
			sphere_body, wrapper_body, input, output);
	}
	virtual void update_filter(s_havok_tree_body_view const *sphere_body, s_havok_tree_type_view **wrapper_body,
		s_havok_tree_filter_context const *context)
	{
		// The virtual signature has the reversed agent's types. This call has the sphere first.
		havok_welder_update_filter((s_havok_tree_type_view **)sphere_body, (s_havok_tree_body_view const *)wrapper_body, context);
	}
#endif
};

// Makes the welder for a pair of bodies.
// The fourth factory argument supplies the contact manager for the child agents.
// @retail 0x2fb0f0
c_havok_sphere_welder *__cdecl havok_sphere_welder_create(long body_a, long body_b, long input, long contact_manager)
{
	return new c_havok_sphere_welder(contact_manager);
}

// The welder uses this view for the sphere, the wrapper, the tree, the collection and its parts.
// The size, flags, reference count and user value follow the virtual table pointer.
// The fourth word holds the child pointer. The wrapper points to the tree, and the tree points
// to the collection. The welder asks shapes for their kind and the collection for a part.
class c_havok_sphere_weld_shape
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual long kind() const { return 0; }
	virtual void unused_get_bounds_slot() {}
	virtual void unused_reach_slot() {}
	virtual void unused_cast_ray_slot() {}
	virtual void unused_collect_ray_hits_slot() {}
	virtual void unused_child_count_slot() {}
	virtual void unused_first_key_slot() {}
	virtual void unused_next_key_slot() {}
	// Returns the shape for the given key. The collection can build a temporary shape
	// in the supplied buffer.
	virtual c_havok_sphere_weld_shape const *part(long key, char *buffer) const { return 0; }

	char shape_header_fields[8];
	c_havok_sphere_weld_shape const *child;
};

struct s_havok_sphere_weld_body
{
	c_havok_sphere_weld_shape const *shape;
	long key;
	void const *placement;
	s_havok_sphere_weld_body const *parent;

	s_havok_sphere_weld_body() {}

	// The child inherits the wrapper's placement and key.
	s_havok_sphere_weld_body(s_havok_sphere_weld_body const *parent_, void const *placement_, c_havok_sphere_weld_shape const *wrapper)
	{
		placement = placement_;
		parent = parent_;
		c_havok_sphere_weld_shape const *child = wrapper->child;
		key = parent->key;
		shape = child;
	}
	void set_shape(c_havok_sphere_weld_shape const *shape_, long key_)
	{
		shape = shape_;
		key = key_;
	}
};

// The step settings put the separation cache flag, merge distance and slide limit before the plane tolerance.
struct s_havok_contact_plane_settings
{
	char cache_and_contact_settings[0xc];
	// An edge or vertex contact can lie this far in front of a retained plane and still count as redundant.
	float plane_tolerance;
};

// The settings of a query. s_havok_contact_query_input has the same first three fields.
struct s_havok_sphere_weld_input
{
	s_havok_transform_factory_table const *dispatcher;
	long filter;
	float tolerance;
	s_havok_contact_plane_settings const *settings;
};

// The agent of the sphere and one part. For a triangle the welder reads id and terms, which are those of
// c_havok_sphere_triangle_agent. Other parts use c_havok_part_agent::process_contacts.
// The virtual functions stand in the order of c_havok_part_agent in havok_agent_queries.h.
class c_havok_triangle_part_agent
{
public:
	virtual void destructor_slot() {}
	virtual void penetration_query_slot() {}
	virtual void closest_points_slot() {}
	virtual void linear_cast_slot() {}
	virtual void process_collision(void const *sphere_body, void const *part_body, void const *input, void *output) {}

	unsigned short size_and_flags;
	unsigned short reference_count;
	long owner;
	unsigned short id;
	float terms[k_havok_triangle_term_count];
};

// Gives out the contact IDs and takes them back. An ID of 0xffff refuses a new contact.
class c_havok_triangle_contact_manager
{
public:
	virtual void destructor_slot() {}
	virtual unsigned short add(void const *sphere_body, void const *part_body, void const *input, void const *hit) { return 0; }
	virtual void remove(unsigned short id) {}
};

// The welder's own list of agents, one entry for each part near the sphere.
class c_havok_sphere_weld_agents
{
public:
	char agent_header[8];
	c_havok_triangle_contact_manager *manager;
	s_havok_part_agent_entry *entries;
	long entry_count;

	__forceinline long count() const
	{
		return entry_count;
	}
};

struct s_havok_sphere_weld_hit
{
	s_havok_triangle_contact_vector point;
	s_havok_triangle_contact_vector normal;
	unsigned short id;
	char alignment_padding[0x30 - 0x22];
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_sphere_weld_hits, s_havok_sphere_weld_hit);

struct s_havok_sphere_triangle_test_body;

class c_havok_sphere_triangle_agent;

class c_havok_repeated_plane_result
{
public:
	c_havok_repeated_plane_result(bool value_) : value(value_) {}

	char value;
};

// Exchanges two candidates along with their agents and part keys.
inline void havok_sphere_welder_swap_candidates(s_havok_triangle_contact_candidate &first, s_havok_triangle_contact_candidate &second)
{
	s_havok_triangle_contact_candidate const held = first;
	first = second;
	second = held;
}

// Returns the distance of a contact from the plane of a closer one.
// Positive distances lie in front of the closer contact's plane.
__forceinline float havok_sphere_welder_plane_distance(s_havok_triangle_contact_candidate const *other, s_havok_triangle_contact_candidate const *closer)
{
	__m128 const product = _mm_mul_ps(_mm_sub_ps(other->point.value, closer->point.value), closer->normal.value);
	float along;
	_mm_store_ss(&along, _mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_y), product)));
	return along;
}

// Return true if the other contact must survive this comparison with a closer or equally close contact.
// A penetration deeper than 0.1 always survives. Otherwise the point must lie in front of the
// retained contact's plane by more than the tolerance.
__forceinline bool havok_weld_contact_is_distinct(s_havok_triangle_contact_candidate const *other, s_havok_triangle_contact_candidate const *closer, float tolerance)
{
	if (other->point.value.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane] < k_havok_sphere_weld_deep_separation)
	{
		return true;
	}
	if (havok_sphere_welder_plane_distance(other, closer) <= tolerance)
	{
		return false;
	}
	return true;
}

// Return a result whose value is true if the welder can discard the other contact.
// Its penetration must be at most 0.1, and it must lie behind the retained contact's plane
// or no farther in front of it than the tolerance. The two contacts can be equally close.
__forceinline c_havok_repeated_plane_result havok_weld_contact_is_redundant(s_havok_triangle_contact_candidate const *other, s_havok_triangle_contact_candidate const *closer, float tolerance)
{
	return c_havok_repeated_plane_result(!havok_weld_contact_is_distinct(other, closer, tolerance));
}

// Returns the function that makes the agent for two kinds of shapes.
static __forceinline s_havok_transform_child_factory havok_sphere_welder_get_factory(s_havok_transform_factory_table const *dispatcher, long kind_a, long kind_b)
{
	return dispatcher->handlers[kind_a][kind_b];
}

// Updates the contacts of the sphere with all parts of the collection near it.
// The welder gathers triangle contacts and lets other shapes report directly. It selects the smallest
// signed separation first so each retained contact can rule out redundant hits at that distance or farther.
// @retail 0x2fb150
void c_havok_sphere_contact_welder::havok_sphere_welder_update_contacts(
	void const *sphere_body, void const *wrapper_body, void const *collision_input, s_havok_collision_output *output)
{
	// The query and overlap code use different views of the same bodies and agent.
	s_havok_sphere_weld_body const *sphere = (s_havok_sphere_weld_body const *)sphere_body;
	s_havok_sphere_weld_body const *wrapper = (s_havok_sphere_weld_body const *)wrapper_body;
	s_havok_sphere_weld_input const *input = (s_havok_sphere_weld_input const *)collision_input;
	c_havok_sphere_weld_agents *agents = (c_havok_sphere_weld_agents *)this;
	s_havok_sphere_weld_body tree_body(wrapper, wrapper->placement, wrapper->shape);
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(sphere, &tree_body, input, havok_create_pair_agent);
	s_havok_triangle_contact_stack contacts(agents->count());
	__declspec(align(16)) char buffer[k_havok_part_buffer_size];
	c_havok_sphere_weld_shape const *tree = tree_body.shape;
	s_havok_sphere_weld_body part;
	part.parent = wrapper;
	part.placement = wrapper->placement;

	// Each nearby triangle that passes the filter gets an entry in contacts, even on a miss.
	for (long i = 0; i < agents->count(); i++)
	{
		s_havok_part_agent_entry const *entry = &agents->entries[i];
		// A comparison with the shared empty agent skips filtered parts.
		if ((s_havok_empty_agent_storage *)entry->agent == havok_get_empty_pair_agent())
		{
			continue;
		}
		c_havok_sphere_weld_shape const *shape = tree->child->part(entry->key, buffer);
		part.set_shape(shape, entry->key);
		c_havok_sphere_weld_shape const *sphere_shape = sphere->shape;
		// The registered factory identifies agents with a triangle contact ID and cached projection terms.
		if (havok_sphere_welder_get_factory(input->dispatcher, sphere_shape->kind(), shape->kind())
			== (s_havok_transform_child_factory)havok_sphere_triangle_agent_create)
		{
			if (contacts.size == (long)(contacts.capacity_and_flags & k_havok_array_capacity_mask))
			{
				havok_array_double_capacity(&contacts, sizeof(s_havok_triangle_contact_candidate));
			}
			contacts.size++;
			c_havok_triangle_part_agent *agent = (c_havok_triangle_part_agent *)entry->agent;
			long const index = contacts.size - 1;
			contacts.data[index].agent = agent;
			contacts.data[index].part = shape;
			contacts.data[index].key = entry->key;
			// A miss leaves the distance at its maximum, so it sorts after all hits.
			contacts.data[index].point.value.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane] = k_real_max;
			s_havok_triangle_contact_candidate *contact = &contacts.data[index];
			// The candidate starts with the point and normal written by the triangle test.
			contact->contact_kind = havok_sphere_triangle_get_contact(
				(s_havok_sphere_triangle_test_body const *)sphere, (s_havok_sphere_triangle_test_body const *)&part,
				(s_havok_contact_query_input const *)input, agent->terms, (s_havok_sphere_triangle_test_contact *)contact);
		}
		else
		{
			entry->agent->process_contacts(sphere, &part, input, output);
		}
	}

	// Redundant edge and vertex hits move past the active range.
	long active_count = contacts.size;
	for (long i = 0; i < active_count; i++)
	{
		s_havok_triangle_contact_candidate *first = &contacts.data[i];
		float closest_distance = first->point.value.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane];
		long closest = i;
		for (long j = i; j < active_count; j++)
		{
			if (contacts.data[j].point.value.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane] < closest_distance)
			{
				closest_distance = contacts.data[j].point.value.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane];
				closest = j;
			}
		}
		havok_sphere_welder_swap_candidates(contacts.data[closest], *first);
		s_havok_triangle_contact_candidate const *closer = &contacts.data[i];
		for (long j = i + 1; j < active_count; )
		{
			if (contacts.data[j].contact_kind == _havok_sphere_triangle_edge_or_corner
				&& havok_weld_contact_is_redundant(&contacts.data[j], closer, input->settings->plane_tolerance).value)
			{
				contacts.data[j].contact_kind = _havok_sphere_triangle_miss;
				havok_sphere_welder_swap_candidates(contacts.data[j], contacts.data[active_count - 1]);
				active_count--;
				continue;
			}
			j++;
		}
	}

	// The other hits go to the output, with a new ID if they have none. Misses and discarded entries return
	// their IDs to the manager.
	for (long k = 0; k < contacts.size; k++)
	{
		if (contacts.data[k].contact_kind)
		{
			// The growable array view reserves one output point with room for its ID.
			s_havok_sphere_weld_hit *hit = &((s_havok_sphere_weld_hits *)output->points)->next_slot();
			s_havok_triangle_contact_candidate const *kept = &contacts.data[k];
			hit->point = kept->point;
			hit->normal = kept->normal;
			if (contacts.data[k].agent->id == k_havok_contact_id_none)
			{
				part.parent = wrapper;
				part.placement = wrapper->placement;
				// The part is fetched again because later queries may have reused its buffer.
				c_havok_sphere_weld_shape const *shape = tree->child->part(contacts.data[k].key, buffer);
				s_havok_triangle_contact_candidate *added = &contacts.data[k];
				part.set_shape(shape, added->key);
				added->agent->id = agents->manager->add(sphere, &part, input, hit);
			}
			unsigned short const id = contacts.data[k].agent->id;
			if (id != k_havok_contact_id_none)
			{
				hit->id = id;
			}
			else
			{
				output->points->count--;
			}
		}
		else
		{
			unsigned short const id = contacts.data[k].agent->id;
			if (id != k_havok_contact_id_none)
			{
				agents->manager->remove(id);
				contacts.data[k].agent->id = k_havok_contact_id_none;
			}
		}
	}
}
