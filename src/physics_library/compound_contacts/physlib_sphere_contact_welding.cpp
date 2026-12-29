// @flags /O2 /GL- /GX
// The sphere welder updates the contacts of a sphere with a collection of shapes, such as a surface
// made of triangles. The collection sits in a tree, and the tree in a wrapper. The welder keeps face hits
// and discards shallow edge or vertex hits covered by a closer or equally close contact.
// A shallow hit penetrates by at most 0.1. A covered hit lies behind the plane of the other contact,
// or in front of it by no more than the plane tolerance.
// Other shapes report their contacts directly. The welder keeps a collision agent for each nearby
// part to test it against the sphere. Parts rejected by the filter share one empty agent.
// Start with physlib_sphere_welder_update_contacts at the end. It makes three passes.
// The first tests the sphere against nearby triangles that pass the collision filter.
// The second visits hits in order of increasing signed separation. It drops shallow edge or vertex
// hits covered by a closer or equally close contact. The third reports the remaining hits
// that already have an ID or get one from the manager. It gives back the IDs of misses
// and discarded hits.
// The fourth coordinate of each hit point holds the signed gap, negative for penetration.
// The types above it are views of the bodies, shapes, agents and settings that it reads.
#include "physlib_shuffle_orders.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_triangle_contact_stack.h"
#include "physlib_weld_shape_arrays.h"
#include "physlib_shape_type_names.h"
#include "physlib_bounded_pair_agent.h"
#include "physlib_growable_array.h"
#include "physlib_agent_queries.h"
#include "physlib_transform_agent.h"
#include <xmmintrin.h>
#include "physlib_sphere_contact_welding.h"
#include "physlib_sphere_triangle_creation.h"
#include "physlib_empty_agent_singleton.h"
#include "physlib_virtual_methods.h"

#define k_physlib_sphere_weld_deep_separation -0.1f

// The agent of a sphere and a collection of shapes. It keeps an agent for each part near the sphere.
class c_physlib_sphere_welder : public c_physlib_bounded_pair_agent
{
public:
	c_physlib_sphere_welder(long contact_manager) : c_physlib_bounded_pair_agent(contact_manager) {}

	PHYSLIB_AGENT_METHODS
};

// Defines the welder's virtual methods for the PC version. Each entry is the call that one method makes.
// The matching build leaves the methods out (physlib_virtual_methods.h). They stand in the order of the
// original's table of virtual functions at 0x412fb0.
DEFINE_PHYSLIB_AGENT_METHODS(c_physlib_sphere_welder,
	((c_physlib_tree_penetration_query *)this)->physlib_welder_agent_penetrations(a, b, input, collector),
	((c_physlib_tree_closest_points *)this)->physlib_welder_agent_closest_points(a, b, input, collector),
	((c_physlib_tree_linear_cast *)this)->physlib_welder_agent_linear_cast(a, b, input, collector, start_collector),
	((c_physlib_sphere_contact_welder *)this)->physlib_sphere_welder_update_contacts(a, b, input, output),
	c_physlib_bounded_pair_agent::cleanup(),
	physlib_welder_update_filter((s_physlib_tree_type_view **)a, (s_physlib_tree_body_view const *)b, context))

// Makes the welder for a pair of bodies.
// The fourth factory argument supplies the contact manager for the child agents.
// @retail 0x2fb0f0
c_physlib_sphere_welder *__cdecl physlib_sphere_welder_create(long body_a, long body_b, long input,
	long contact_manager)
{
	return new c_physlib_sphere_welder(contact_manager);
}

// The welder uses this view for the sphere, the wrapper, the tree, the collection and its parts.
// The size, flags, reference count and user value follow the virtual table pointer.
// The fourth word holds the child pointer. The wrapper points to the tree, and the tree points
// to the collection. The welder asks shapes for their kind and the collection for a part.
class c_physlib_sphere_weld_shape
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
	virtual c_physlib_sphere_weld_shape const *part(long key, char *buffer) const { return 0; }

	char shape_header_fields[8];
	c_physlib_sphere_weld_shape const *child;
};

// A body as the welder sees it holds a shape, a key, a placement and a parent.
// The tree body inherits the wrapper's key. A part body uses the part's key in the collection.
struct s_physlib_sphere_weld_body
{
	c_physlib_sphere_weld_shape const *shape;
	long key;
	void const *placement;
	s_physlib_sphere_weld_body const *parent;

	s_physlib_sphere_weld_body() {}

	// Build a body for the wrapper's child shape using the supplied placement and the parent's key.
	s_physlib_sphere_weld_body(s_physlib_sphere_weld_body const *parent_, void const *placement_, c_physlib_sphere_weld_shape const *wrapper)
	{
		placement = placement_;
		parent = parent_;
		c_physlib_sphere_weld_shape const *child = wrapper->child;
		key = parent->key;
		shape = child;
	}
	void set_shape(c_physlib_sphere_weld_shape const *shape_, long key_)
	{
		shape = shape_;
		key = key_;
	}
};

// The step settings put the separation cache flag, merge distance and slide limit before the plane tolerance.
struct s_physlib_contact_plane_settings
{
	char cache_and_contact_settings[0xc];
	// An edge or vertex contact can lie this far in front of a retained plane and still count as redundant.
	float plane_tolerance;
};

// The settings of a query. s_physlib_contact_query_input has the same first three fields.
struct s_physlib_sphere_weld_input
{
	s_physlib_transform_factory_table const *dispatcher;
	long filter;
	float tolerance;
	s_physlib_contact_plane_settings const *settings;
};

// The agent of the sphere and one part. For a triangle the welder reads id and terms, which are those of
// c_physlib_sphere_triangle_agent. Other parts use c_physlib_part_agent::process_contacts.
// The virtual functions stand in the order of c_physlib_part_agent in physlib_agent_queries.h.
class c_physlib_triangle_part_agent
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
	float terms[k_physlib_triangle_term_count];
};

// Gives out the contact IDs and takes them back. The ID k_physlib_contact_id_none refuses a new contact.
class c_physlib_triangle_contact_manager
{
public:
	virtual void destructor_slot() {}
	virtual unsigned short add(void const *sphere_body, void const *part_body, void const *input, void const *hit) { return 0; }
	virtual void remove(unsigned short id) {}
};

// The welder's own list of agents, one entry for each part near the sphere.
class c_physlib_sphere_weld_agents
{
public:
	char agent_header[8];
	c_physlib_triangle_contact_manager *manager;
	s_physlib_part_agent_entry *entries;
	long entry_count;

	__forceinline long count() const
	{
		return entry_count;
	}
};

// One contact point in the output, with the ID that the manager gave it.
struct s_physlib_sphere_weld_hit
{
	s_physlib_triangle_contact_vector point;
	s_physlib_triangle_contact_vector normal;
	unsigned short id;
	char alignment_padding[0x30 - 0x22];
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_sphere_weld_hits, s_physlib_sphere_weld_hit);

struct s_physlib_sphere_triangle_test_body;

class c_physlib_sphere_triangle_agent;

// The answer to whether the welder can discard a contact.
class c_physlib_redundant_contact_result
{
public:
	c_physlib_redundant_contact_result(bool value_) : value(value_) {}

	char value;
};

// Exchanges two candidates along with their agents and part keys.
inline void physlib_sphere_welder_swap_candidates(s_physlib_triangle_contact_candidate &first, s_physlib_triangle_contact_candidate &second)
{
	s_physlib_triangle_contact_candidate const held = first;
	first = second;
	second = held;
}

// Returns the distance of a contact from the plane of a closer one.
// Positive distances lie in front of the closer contact's plane.
__forceinline float physlib_sphere_welder_plane_distance(s_physlib_triangle_contact_candidate const *other, s_physlib_triangle_contact_candidate const *closer)
{
	__m128 const product = _mm_mul_ps(_mm_sub_ps(other->point.value, closer->point.value), closer->normal.value);
	float along;
	_mm_store_ss(&along, _mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_y), product)));
	return along;
}

// Returns true if the other contact must survive this comparison with a closer or equally close contact.
// A penetration deeper than 0.1 always survives. Otherwise the point must lie in front of the
// retained contact's plane by more than the tolerance.
__forceinline bool physlib_weld_contact_is_distinct(s_physlib_triangle_contact_candidate const *other, s_physlib_triangle_contact_candidate const *closer, float tolerance)
{
	if (other->point.value.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] < k_physlib_sphere_weld_deep_separation)
	{
		return true;
	}
	if (physlib_sphere_welder_plane_distance(other, closer) <= tolerance)
	{
		return false;
	}
	return true;
}

// Tells whether the welder can discard the other contact.
// Its penetration must be at most 0.1, and it must lie behind the retained contact's plane
// or no farther in front of it than the tolerance. The two contacts can be equally close.
__forceinline c_physlib_redundant_contact_result physlib_weld_contact_is_redundant(s_physlib_triangle_contact_candidate const *other, s_physlib_triangle_contact_candidate const *closer, float tolerance)
{
	return c_physlib_redundant_contact_result(!physlib_weld_contact_is_distinct(other, closer, tolerance));
}

// Returns the function that makes the agent for two kinds of shapes.
static __forceinline s_physlib_transform_child_factory physlib_sphere_welder_get_factory(s_physlib_transform_factory_table const *dispatcher, long kind_a, long kind_b)
{
	return dispatcher->handlers[kind_a][kind_b];
}

// Updates the contacts of the sphere with all parts of the collection near it.
// The welder gathers triangle contacts and lets other shapes report directly. It selects the smallest
// signed separation first so each retained contact can rule out redundant hits at that distance or farther.
// @retail 0x2fb150
void c_physlib_sphere_contact_welder::physlib_sphere_welder_update_contacts(
	void const *sphere_body, void const *wrapper_body, void const *collision_input, s_physlib_collision_output *output)
{
	// The query and overlap code use different views of the same bodies and agent.
	s_physlib_sphere_weld_body const *sphere = (s_physlib_sphere_weld_body const *)sphere_body;
	s_physlib_sphere_weld_body const *wrapper = (s_physlib_sphere_weld_body const *)wrapper_body;
	s_physlib_sphere_weld_input const *input = (s_physlib_sphere_weld_input const *)collision_input;
	c_physlib_sphere_weld_agents *agents = (c_physlib_sphere_weld_agents *)this;
	s_physlib_sphere_weld_body tree_body(wrapper, wrapper->placement, wrapper->shape);
	((c_physlib_tree_overlap_updater *)this)->physlib_tree_agent_update_overlaps(sphere, &tree_body, input, physlib_create_pair_agent);
	s_physlib_triangle_contact_stack contacts(agents->count());
	__declspec(align(16)) char buffer[k_physlib_part_buffer_size];
	c_physlib_sphere_weld_shape const *tree = tree_body.shape;
	s_physlib_sphere_weld_body part;
	part.parent = wrapper;
	part.placement = wrapper->placement;

	// Each nearby triangle that passes the filter gets an entry in contacts, even on a miss.
	for (long i = 0; i < agents->count(); i++)
	{
		s_physlib_part_agent_entry const *entry = &agents->entries[i];
		// A comparison with the shared empty agent skips filtered parts.
		if ((s_physlib_empty_agent_storage *)entry->agent == physlib_get_empty_pair_agent())
		{
			continue;
		}
		c_physlib_sphere_weld_shape const *shape = tree->child->part(entry->key, buffer);
		part.set_shape(shape, entry->key);
		c_physlib_sphere_weld_shape const *sphere_shape = sphere->shape;
		// The registered factory identifies agents with a triangle contact ID and cached projection terms.
		if (physlib_sphere_welder_get_factory(input->dispatcher, sphere_shape->kind(), shape->kind())
			== (s_physlib_transform_child_factory)physlib_sphere_triangle_agent_create)
		{
			if (contacts.size == (long)(contacts.capacity_and_flags & k_physlib_array_capacity_mask))
			{
				physlib_array_double_capacity(&contacts, sizeof(s_physlib_triangle_contact_candidate));
			}
			contacts.size++;
			c_physlib_triangle_part_agent *agent = (c_physlib_triangle_part_agent *)entry->agent;
			long const index = contacts.size - 1;
			contacts.data[index].agent = agent;
			contacts.data[index].part = shape;
			contacts.data[index].key = entry->key;
			// A miss leaves the distance at its maximum, so it sorts after all hits.
			contacts.data[index].point.value.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = k_real_max;
			s_physlib_triangle_contact_candidate *contact = &contacts.data[index];
			// The candidate starts with the point and normal written by the triangle test.
			contact->contact_kind = physlib_sphere_triangle_get_contact(
				(s_physlib_sphere_triangle_test_body const *)sphere, (s_physlib_sphere_triangle_test_body const *)&part,
				(s_physlib_contact_query_input const *)input, agent->terms, (s_physlib_sphere_triangle_test_contact *)contact);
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
		s_physlib_triangle_contact_candidate *first = &contacts.data[i];
		float closest_distance = first->point.value.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane];
		long closest = i;
		for (long j = i; j < active_count; j++)
		{
			if (contacts.data[j].point.value.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] < closest_distance)
			{
				closest_distance = contacts.data[j].point.value.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane];
				closest = j;
			}
		}
		physlib_sphere_welder_swap_candidates(contacts.data[closest], *first);
		s_physlib_triangle_contact_candidate const *closer = &contacts.data[i];
		for (long j = i + 1; j < active_count; )
		{
			if (contacts.data[j].contact_kind == _physlib_sphere_triangle_edge_or_corner
				&& physlib_weld_contact_is_redundant(&contacts.data[j], closer, input->settings->plane_tolerance).value)
			{
				contacts.data[j].contact_kind = _physlib_sphere_triangle_miss;
				physlib_sphere_welder_swap_candidates(contacts.data[j], contacts.data[active_count - 1]);
				active_count--;
				continue;
			}
			j++;
		}
	}

	// Keep a hit in the output if it already has an ID or the manager gives it one.
	// If the manager refuses, give back the output slot. Return the IDs of misses
	// and discarded entries to the manager.
	for (long k = 0; k < contacts.size; k++)
	{
		if (contacts.data[k].contact_kind)
		{
			// The growable array view reserves one output point with room for its ID.
			s_physlib_sphere_weld_hit *hit = &((s_physlib_sphere_weld_hits *)output->points)->next_slot();
			s_physlib_triangle_contact_candidate const *kept = &contacts.data[k];
			hit->point = kept->point;
			hit->normal = kept->normal;
			if (contacts.data[k].agent->id == k_physlib_contact_id_none)
			{
				part.parent = wrapper;
				part.placement = wrapper->placement;
				// The part is fetched again because later queries may have reused its buffer.
				c_physlib_sphere_weld_shape const *shape = tree->child->part(contacts.data[k].key, buffer);
				s_physlib_triangle_contact_candidate *added = &contacts.data[k];
				part.set_shape(shape, added->key);
				added->agent->id = agents->manager->add(sphere, &part, input, hit);
			}
			unsigned short const id = contacts.data[k].agent->id;
			if (id != k_physlib_contact_id_none)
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
			if (id != k_physlib_contact_id_none)
			{
				agents->manager->remove(id);
				contacts.data[k].agent->id = k_physlib_contact_id_none;
			}
		}
	}
}
