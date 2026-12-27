/* Collision agents test two bodies for overlaps, closest points, hits along a path and lasting contacts.
   Start with havok_create_pair_agent and c_havok_part_agent at the end of this file. The first makes the agent
   for a pair of bodies and the second lists what an agent does. The classes before them are views of single
   agents, each with only the queries and fields that its callers need: trees of child shapes first, then
   transformed children and pairs of particular shapes.
   A query collector receives callbacks for hits. A collision update appends points to a shared list.
   Each body supplies a shape, a key identifying it in its parent, a placement and the parent itself.
   The placement holds the previous and current centers of mass and the shape's world transform.
   Reversed queries return hits in the caller's order. */

#ifndef HAVOK_AGENT_QUERIES_H
#define HAVOK_AGENT_QUERIES_H

#include <xmmintrin.h>
#include "layout_checks.h"
#include "havok_collision_output.h"
#include "havok_shape_type_names.h"
#include "pair_agent_base.h"

class c_havok_transform_child_agent;
class c_havok_part_agent;

/* The tree writes candidate keys into the caller's buffer before growing the array. */
enum { k_havok_tree_inline_key_count = 128 };

/* The tree agent keeps a key and an agent for each candidate child. Queries read the address in
   s_havok_child_agent_entry as a pointer to the agent. Filtered children share an empty agent.
   s_havok_overlap_agent_entry sees only the penetration query on the agent. */
struct s_havok_part_agent_entry
{
	long key;
	long unused_word;  /* No code here sets or reads it. Copies of the whole entry carry it along. */
	c_havok_part_agent *agent;
};

struct s_havok_part_agent_array
{
	s_havok_part_agent_entry *data;
	long size;
};

/* Returns a pointer just past the last child agent entry. The end of the list
   comes from a helper to match the original's code. */
inline s_havok_part_agent_entry *havok_part_agents_end(s_havok_part_agent_array &array)
{
	return array.data + array.size;
}

/* Queries walk the child list of the bounded pair agent. */
class c_havok_part_agent_list
{
public:
	char agent_header[0xc];  /* Virtual table, block size, reference count and contact manager. */
	s_havok_part_agent_array children;
};

/* The dispatcher selects a factory by the two shape types. */
typedef c_havok_part_agent *(__cdecl *s_havok_pair_agent_factory)(void const *first_body, void const *second_body,
	void const *input, void *contact_manager);

/* Search the tree around the other body. The factory supplies agents for new children.
   When reuse is enabled, movement of each corner by at most half the tolerance on each axis skips the search. */
class c_havok_tree_overlap_updater
{
public:
	void havok_tree_agent_update_overlaps(
		void const *other_body, void const *tree_body, void const *input, s_havok_pair_agent_factory factory);
};

/* Finds candidate children for a cast, which tests a moving body for hits along its path.
   The search box extends along the path. The tree supplies the child shapes.
   Creating their agents uses the moving body as parent and takes its placement. The cast itself
   uses the tree body as parent and takes the tree's placement. */
class c_havok_tree_swept_updater
{
public:
	void havok_tree_agent_update_swept_overlaps(
		void const *other_body, void const *tree_body, void const *input, s_havok_pair_agent_factory factory);
};

/* Reports overlapping child pairs to a collector, an object that receives the pairs
   and can stop the search. A welder is an agent for a tree inside a wrapper.
   When it updates contacts, it drops redundant or hidden contacts between neighboring children.
   Its overlap queries search the tree like the others. */
class c_havok_tree_penetration_query
{
public:
	void havok_tree_agent_penetrations(
		void const *other_body, void const *tree_body, void const *input, void *collector);
	void havok_reversed_convex_welder_penetrations(
		void const *wrapper_body, void const *convex_body, void const *input, void *collector);
	void havok_welder_agent_penetrations(
		void const *other_body, void const *wrapper_body, void const *input, void *collector);
	void havok_reversed_sphere_welder_penetrations(
		void const *wrapper_body, void const *sphere_body, void const *input, void *collector);
};

/* Cast against each candidate child. The optional start collector receives contacts at the start.
   Reversed casts also reverse the path before testing the wrapped tree. */
class c_havok_tree_linear_cast : public c_havok_part_agent_list
{
public:
	void havok_tree_agent_linear_cast(
		void const *other_body, void const *tree_body, void const *input, void *collector,
		void *start_collector);
	void havok_welder_agent_linear_cast(
		void const *other_body, void const *wrapper_body, void const *input, void *collector,
		void *start_collector);
	void havok_reversed_convex_welder_cast(
		void const *wrapper_body, void const *convex_body, void const *input, void *collector,
		void *start_collector);
	void havok_reversed_sphere_welder_cast(
		void const *wrapper_body, void const *sphere_body, void const *input, void *collector,
		void *start_collector);
};

/* Each candidate agent reports its closest points to the same collector. */
class c_havok_tree_closest_points : public c_havok_part_agent_list
{
public:
	void havok_tree_agent_closest_points(
		void const *other_body, void const *tree_body, void const *input, void *collector);
	void havok_reversed_convex_welder_proximity(
		void const *wrapper_body, void const *convex_body, void const *input, void *collector);
	void havok_welder_agent_closest_points(
		void const *other_body, void const *wrapper_body, void const *input, void *collector);
	void havok_reversed_sphere_welder_proximity(
		void const *wrapper_body, void const *sphere_body, void const *input, void *collector);
};

/* Overlap, distance, filter and contact queries all forward to the same child agent. */
class c_havok_transform_child_view
{
public:
	char agent_header[0xc];  /* Virtual table, block size, reference count and contact manager. */
	c_havok_transform_child_agent *child_agent;
};

struct s_havok_transform_query_side;
struct s_havok_transform_contact_array;
struct s_havok_swapped_cast_query;
class c_havok_typed_shape_view;

/* The child agent handles both body orders. Reversing the pair flips only new contact normals.
   transform_body supplies the wrapper shape and its placement. The long arguments carry addresses. */
class c_havok_transform_agent_view : public c_havok_transform_child_view
{
public:
	void havok_transform_agent_collect_contacts(s_havok_transform_query_side const *transform_body,
		long other_body, long input, long hits);
	void havok_transform_agent_linear_cast(s_havok_transform_query_side const *transform_body,
		long other_body, long input, long cast_collector, long start_collector);
	void havok_transform_agent_collect_contacts_swapped(long other, s_havok_transform_query_side const *transform_body,
		long input, s_havok_transform_contact_array **hits);
};

CHECK_OFFSET(c_havok_transform_agent_view, child_agent, 0xc);

/* Tests the moving body against the transformed child. With the wrapper second,
   the cast reverses direction before querying the child. The argument other points
   to the first field of the moving body, which holds its shape pointer. */
class c_havok_transform_agent_swapped_view : public c_havok_transform_agent_view
{
public:
	void havok_transform_agent_linear_cast_swapped(c_havok_typed_shape_view **other,
		s_havok_transform_query_side const *transform_body, s_havok_swapped_cast_query const *query,
		void *collector, void *start_collector);
};

/* Compose the child transform with its parent before testing the child for overlap. */
class c_havok_transform_overlap_view : public c_havok_transform_child_view
{
public:
	void havok_transform_agent_penetrations(
		void const *transform_body, void const *other_body, void const *input, void *collector);
	void havok_transform_agent_penetrations_swapped(
		void const *other_body, void const *transform_body, void const *input, void *collector);
};

/* Reports the pair to the collector if either contact has negative separation.
   The agent reuses the triangle's stored inverse edge lengths and area measurements. */
class c_havok_capsule_triangle_overlap
{
public:
	void havok_capsule_triangle_agent_penetrations(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector);
};

/* Reports the pair to the collector if the capsules overlap.
   The distance between their axes must be less than the sum of their radii. */
class c_havok_capsule_capsule_overlap_view
{
public:
	void havok_capsule_capsule_agent_penetrations(
		void const *first_body, void const *second_body, void const *input, void *collector);
};

/* Pass the new filter to the agent for the transformed child. */
class c_havok_transform_filter_view : public c_havok_transform_child_view
{
public:
	void havok_transform_agent_update_filter(void const *transform_body, void const *other_body, void *input);
	void havok_transform_agent_update_filter_swapped(
		void const *other_body, void const *transform_body, void *input);
};

class c_havok_multisphere_contact_owner;

/* Updates each sphere's contact with the triangle and appends accepted points to the collision output.
   A multisphere combines several spheres in one shape. The agent keeps the terms for computing
   triangle weights and one contact ID per sphere.
   This view of c_havok_multisphere_triangle_agent gives the update a typed contact owner. */
class c_havok_multisphere_update_view
{
public:
	char reference_header[8];  /* Virtual table, block size and reference count. */
	c_havok_multisphere_contact_owner *owner;
	float terms[k_havok_triangle_term_count];
	/* Reverse sphere order, k_havok_contact_id_none for an unused slot. */
	unsigned short contact_ids[k_havok_multisphere_capacity];

	void havok_multisphere_triangle_agent_update(
		void const *multisphere_body, void const *triangle_body, void const *input, void *collision_output);
};

class c_havok_multiray_contact_owner;

/* Whether the contact manager accepted a point. This one-byte result matches the original's code. */
struct s_havok_ray_contact_validity
{
	char value;

	s_havok_ray_contact_validity() {}
	s_havok_ray_contact_validity(bool state) : value((char)state) {}
	__forceinline void operator=(bool state)
	{
		value = (char)state;
	}
	__forceinline s_havok_ray_contact_validity operator==(bool state) const
	{
		return s_havok_ray_contact_validity(value == (char)state);
	}
	__forceinline operator bool() const
	{
		return value != 0;
	}
};

enum { k_havok_inline_ray_contacts = 4 };

/* A ray keeps its contact ID across hits. A miss releases the ID and clears valid without
   clearing id. Read id only while valid is set. The cleanup view reads valid as a bool. */
struct s_havok_multiray_contact_entry
{
	s_havok_ray_contact_validity valid;
	char unused_byte;
	unsigned short id;
};

/* The agent indexes contacts in the same order as its rays. */
struct s_havok_multiray_contact_array
{
	s_havok_multiray_contact_entry *data;
	long size;
	long capacity;  /* The high bit marks storage the array does not own. */

	__forceinline s_havok_multiray_contact_entry &operator[](int index)
	{
		return data[index];
	}
};

CHECK_SIZE(s_havok_ray_contact_validity, 1);
CHECK_SIZE(s_havok_multiray_contact_entry, 4);
CHECK_SIZE(s_havok_multiray_contact_array, 0xc);

/* A ray hit can add one contact. Reversing the pair flips just the new normals. */
class c_havok_multiray_update_view
{
public:
	char reference_header[8];  /* Virtual table, block size and reference count. */
	c_havok_multiray_contact_owner *manager;
	s_havok_multiray_contact_array entries;
	s_havok_multiray_contact_entry inline_entries[k_havok_inline_ray_contacts];

	void havok_multiray_convex_agent_update(
		void const *multiray_body, void const *convex_body, void const *input, s_havok_collision_output *collision_output);
	void havok_convex_multiray_agent_update(
		void const *convex_body, void const *multiray_body, void const *input,
		s_havok_collision_output *collision_output);
};

/* The sphere agent discards redundant triangle edge and vertex contacts before updating IDs. */
class c_havok_sphere_contact_welder
{
public:
	void havok_sphere_welder_update_contacts(
		void const *sphere_body, void const *wrapper_body, void const *collision_input, s_havok_collision_output *output);
	void havok_reversed_sphere_welder_update(
		void const *wrapper_body, void const *sphere_body, void const *input,
		s_havok_collision_output *collision_output);
};

/* Find closest points using the child placement in world space. */
class c_havok_transform_distance_view : public c_havok_transform_child_view
{
public:
	void havok_transform_agent_closest_points(
		void const *transform_body, void const *other_body, void const *input, void *collector);
	void havok_transform_agent_closest_points_swapped(
		void const *other_body, void const *transform_body, void const *input, void *collector);
};

/* Reports the closest contact between a sphere and a box. When the sphere's center is
   inside or on the box, the nearest face supplies the normal regardless of tolerance.
   Outside, the query reports a contact if the separation is at most the tolerance. */
class c_havok_sphere_box_closest_view
{
public:
	void havok_sphere_box_agent_closest(
		void const *sphere_body, void const *box_body, void const *input, void *collector);
};

/* Report the closer contact's point and normal if its separation is strictly below tolerance.
   Ties select the second contact. */
class c_havok_capsule_triangle_distance
{
public:
	void havok_capsule_triangle_agent_closest(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector);
};

/* Refresh the child list and append contacts from each child agent. */
class c_havok_tree_contact_view : public c_havok_part_agent_list
{
public:
	void havok_tree_agent_collect_contacts(
		void const *other_body, void const *tree_body, void const *input, void *collision_output);
};

class c_havok_sphere_box_contact_owner;

/* A sphere and a box keep one contact ID. The owner reclaims it when the contact is lost. */
class c_havok_sphere_box_update
{
public:
	char reference_header[8];  /* Virtual table, block size and reference count. */
	c_havok_sphere_box_contact_owner *owner;
	unsigned short id;  /* k_havok_contact_id_none for no contact. */

	void havok_sphere_box_agent_update(
		void const *sphere_body, void const *box_body, void const *input, void *collision_output);
};

/* Refresh up to three contact IDs and append accepted points to the collision output. */
class c_havok_capsule_triangle_update
{
public:
	void havok_capsule_triangle_agent_update(
		void const *capsule_body, void const *triangle_body, void const *input, void *output);
};

/* Filters hidden contacts across children before refreshing their manifolds.
   A manifold is the set of up to four contact points a child's agent keeps between steps. */
class c_havok_convex_contact_welder
{
public:
	void havok_convex_welder_update_contacts(
		void const *first_body, void const *container_body, void const *input, void *collision_output);
	void havok_reversed_convex_welder_update(
		void const *wrapper_body, void const *convex_body, void const *input,
		s_havok_collision_output *collision_output);
};

/* Returns the agent chosen by the input dispatcher for this ordered pair of shapes. */
c_havok_part_agent *__cdecl havok_create_pair_agent(
	void const *first_body, void const *second_body, void const *input, void *contact_manager);

/* The agent of a pair of bodies, such as one child of a tree and the other body. The functions stand in
   the order of c_havok_transform_agent (havok_transform_agent.h). The two that nobody calls through this
   view take no arguments here. */
class c_havok_part_agent
{
public:
	virtual void destructor_slot() {}
	virtual void penetration_query_slot() {}
	virtual void get_closest_points(
		void const *first_body, void const *second_body, void const *input, void *collector) {}
	/* Reports hits along the moving body's path to the collector. The optional start
	   collector receives contacts at the beginning of the cast. */
	virtual void linear_cast(void const *first_body, void const *second_body, void const *input,
		void *collector, void *start_collector) {}
	virtual void process_contacts(
		void const *first_body, void const *second_body, void const *input, void *collision_output) {}
};

#endif
