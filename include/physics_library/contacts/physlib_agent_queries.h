/* Collision agents test two bodies for overlaps, closest points, hits along a path and lasting contacts.
   Start with physlib_create_pair_agent and c_physlib_part_agent at the end of this file.
   The first creates the agent for a pair. The second lists its operations.
   Collectors receive hits in the caller's body order. Collision updates append points to a shared list.
   The contact manager assigns IDs so an agent can track a contact across updates.

   A body supplies a shape and its placement. Parent links trace a hit back to the root
   body, which has no parent. A collection child has a key that selects its shape.
   A wrapper's child inherits the wrapper's key.
   The placement holds the previous and current centers of mass and the shape's world transform.
   The query classes below are views of the agents. Each exposes just the fields its query needs. */

#ifndef PHYSLIB_AGENT_QUERIES_H
#define PHYSLIB_AGENT_QUERIES_H

#include <xmmintrin.h>
#include "layout_checks.h"
#include "physlib_collision_output.h"
#include "physlib_shape_type_names.h"
#include "pair_agent_base.h"

class c_physlib_transform_child_agent;
class c_physlib_part_agent;

/* A collision tree narrows the search to children whose bounds may overlap the other body.
   The tree writes candidate keys into the caller's buffer before growing the array. */
enum { k_physlib_tree_inline_key_count = 128 };

/* The tree agent keeps a key and an agent for each candidate child. Queries read the address in
   s_physlib_child_agent_entry as a pointer to the agent. Children rejected by the collision
   filter share an empty agent that reports no hits.
   s_physlib_overlap_agent_entry sees only the penetration query on the agent. */
struct s_physlib_part_agent_entry
{
	long key;
	long unused_word;  /* No code here sets or reads it. Copies of the whole entry carry it along. */
	c_physlib_part_agent *agent;
};

struct s_physlib_part_agent_array
{
	s_physlib_part_agent_entry *data;
	long size;
};

/* Returns a pointer just past the last child agent entry. The end of the list
   comes from a helper to match the original's code. */
inline s_physlib_part_agent_entry *physlib_part_agents_end(s_physlib_part_agent_array &array)
{
	return array.data + array.size;
}

/* Queries walk the child list of the bounded pair agent. Its header has the same layout
   as the transform agent's, with a virtual table pointer, block size, reference count
   and contact manager. */
class c_physlib_part_agent_list
{
public:
	char agent_header[sizeof(c_physlib_pair_agent_with_contact_manager)];
	s_physlib_part_agent_array children;
};

/* Creates the agent for a pair of bodies. The two updaters below receive physlib_create_pair_agent here.
   That function looks up the creation handler for the two shape types in the dispatcher. */
typedef c_physlib_part_agent *(__cdecl *t_physlib_pair_agent_factory)(void const *first_body, void const *second_body,
	void const *input, void *contact_manager);

/* Updates the child agents by searching the tree around the other body's bounds
   with a margin of 1.5 times the tolerance. With reuse enabled, the agent skips the
   search if both corners of the expanded box stay within half the tolerance of their
   positions at the last search on each axis. Only new children that pass the
   collision filter go to the factory. */
class c_physlib_tree_overlap_updater
{
public:
	void physlib_tree_agent_update_overlaps(
		void const *other_body, void const *tree_body, void const *input, t_physlib_pair_agent_factory factory);
};

/* Finds candidate children for a cast, which tests a moving body for hits along its path.
   The search box extends along the path. The tree supplies the child shapes.
   Creating their agents uses the moving body as parent and takes its placement. The cast itself
   uses the tree body as parent and takes the tree's placement. */
class c_physlib_tree_swept_updater
{
public:
	void physlib_tree_agent_update_swept_overlaps(
		void const *other_body, void const *tree_body, void const *input, t_physlib_pair_agent_factory factory);
};

/* Reports each overlapping pair of a child and the other body. The collector can stop
   the search unless the query is reversed. A welder is an agent for a tree inside a
   wrapper. It uses the same overlap search and filters hidden or redundant contacts
   with the other body only during contact updates. */
class c_physlib_tree_penetration_query
{
public:
	void physlib_tree_agent_penetrations(
		void const *other_body, void const *tree_body, void const *input, void *collector);
	void physlib_reversed_convex_welder_penetrations(
		void const *wrapper_body, void const *convex_body, void const *input, void *collector);
	void physlib_welder_agent_penetrations(
		void const *other_body, void const *wrapper_body, void const *input, void *collector);
	void physlib_reversed_sphere_welder_penetrations(
		void const *wrapper_body, void const *sphere_body, void const *input, void *collector);
};

/* Cast against each candidate child. The optional start collector receives contacts at the start.
   Reversed casts also reverse the path before testing the wrapped tree. */
class c_physlib_tree_linear_cast : public c_physlib_part_agent_list
{
public:
	void physlib_tree_agent_linear_cast(
		void const *other_body, void const *tree_body, void const *input, void *collector,
		void *start_collector);
	void physlib_welder_agent_linear_cast(
		void const *other_body, void const *wrapper_body, void const *input, void *collector,
		void *start_collector);
	void physlib_reversed_convex_welder_cast(
		void const *wrapper_body, void const *convex_body, void const *input, void *collector,
		void *start_collector);
	void physlib_reversed_sphere_welder_cast(
		void const *wrapper_body, void const *sphere_body, void const *input, void *collector,
		void *start_collector);
};

/* Asks each candidate's agent for closest points with the other body.
   All agents send any hits to the same collector. */
class c_physlib_tree_closest_points : public c_physlib_part_agent_list
{
public:
	void physlib_tree_agent_closest_points(
		void const *other_body, void const *tree_body, void const *input, void *collector);
	void physlib_reversed_convex_welder_closest_points(
		void const *wrapper_body, void const *convex_body, void const *input, void *collector);
	void physlib_welder_agent_closest_points(
		void const *other_body, void const *wrapper_body, void const *input, void *collector);
	void physlib_reversed_sphere_welder_closest_points(
		void const *wrapper_body, void const *sphere_body, void const *input, void *collector);
};

/* A transform wrapper gives its child's position and orientation in the wrapper's frame.
   Overlap, distance, cast, filter and contact queries all reach the same agent with the child first. */
class c_physlib_transform_child_view
{
public:
	char agent_header[sizeof(c_physlib_pair_agent_with_contact_manager)];
	c_physlib_transform_child_agent *child_agent;
};

struct s_physlib_transform_query_side;
struct s_physlib_transform_contact_array;
struct s_physlib_swapped_cast_query;
class c_physlib_typed_shape_view;

/* Collect contacts or cast with the transformed child first. If the wrapper comes second,
   flip only new contact normals. transform_body supplies the wrapper shape and placement.
   The long arguments carry addresses. */
class c_physlib_transform_agent_view : public c_physlib_transform_child_view
{
public:
	void physlib_transform_agent_collect_contacts(s_physlib_transform_query_side const *transform_body,
		long other_body, long input, long hits);
	void physlib_transform_agent_linear_cast(s_physlib_transform_query_side const *transform_body,
		long other_body, long input, long cast_collector, long start_collector);
	void physlib_transform_agent_collect_contacts_swapped(long other,
		s_physlib_transform_query_side const *transform_body, long input, s_physlib_transform_contact_array **hits);
};

CHECK_OFFSET(c_physlib_transform_agent_view, child_agent, 0xc);

/* Tests the moving body against the transformed child. With the wrapper second,
   the cast reverses direction before querying the child. The argument other points
   to the first field of the moving body, which holds its shape pointer. */
class c_physlib_transform_agent_swapped_view : public c_physlib_transform_agent_view
{
public:
	void physlib_transform_agent_linear_cast_swapped(c_physlib_typed_shape_view **other,
		s_physlib_transform_query_side const *transform_body, s_physlib_swapped_cast_query const *query,
		void *collector, void *start_collector);
};

/* Compose the child transform with its parent to test for overlap in world space.
   Reversed queries restore body order but ignore the collector's stop flag. */
class c_physlib_transform_overlap_view : public c_physlib_transform_child_view
{
public:
	void physlib_transform_agent_penetrations(
		void const *transform_body, void const *other_body, void const *input, void *collector);
	void physlib_transform_agent_penetrations_swapped(
		void const *other_body, void const *transform_body, void const *input, void *collector);
};

/* Reports the capsule and triangle if either of two candidate contacts has negative
   separation, meaning the shapes overlap. A capsule is a line segment with a radius.
   The agent caches the triangle's inverse edge lengths, doubled area and its reciprocal. */
class c_physlib_capsule_triangle_overlap
{
public:
	void physlib_capsule_triangle_agent_penetrations(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector);
};

/* Reports the pair to the collector if the capsules overlap.
   The distance between their axes must be less than the sum of their radii. */
class c_physlib_capsule_capsule_overlap_view
{
public:
	void physlib_capsule_capsule_agent_penetrations(
		void const *first_body, void const *second_body, void const *input, void *collector);
};

/* Pass the new filter to the agent for the transformed child. */
class c_physlib_transform_filter_view : public c_physlib_transform_child_view
{
public:
	void physlib_transform_agent_update_filter(void const *transform_body, void const *other_body, void *input);
	void physlib_transform_agent_update_filter_swapped(
		void const *other_body, void const *transform_body, void *input);
};

class c_physlib_multisphere_contact_owner;

/* Updates each sphere's contact with the triangle and appends accepted points to the collision output.
   A multisphere combines several spheres in one shape. The agent keeps one contact ID
   per sphere and the terms for locating a point by its weights at the three triangle corners.
   This view of c_physlib_multisphere_triangle_agent gives the update a typed contact owner. */
class c_physlib_multisphere_update_view
{
public:
	char reference_header[sizeof(c_sized_reference_base)];  /* Virtual table, block size and reference count. */
	c_physlib_multisphere_contact_owner *owner;
	float terms[k_physlib_triangle_term_count];
	/* Reverse sphere order, k_physlib_contact_id_none for an unused slot. */
	unsigned short contact_ids[k_physlib_multisphere_capacity];

	void physlib_multisphere_triangle_agent_update(
		void const *multisphere_body, void const *triangle_body, void const *input, void *collision_output);
};

class c_physlib_multiray_contact_owner;

/* This flag is true while the ray holds a contact ID. It takes one byte to match the original's code. */
struct s_physlib_ray_contact_validity
{
	char value;

	s_physlib_ray_contact_validity() {}
	s_physlib_ray_contact_validity(bool state) : value((char)state) {}
	__forceinline void operator=(bool state)
	{
		value = (char)state;
	}
	__forceinline s_physlib_ray_contact_validity operator==(bool state) const
	{
		return s_physlib_ray_contact_validity(value == (char)state);
	}
	__forceinline operator bool() const
	{
		return value != 0;
	}
};

enum { k_physlib_inline_ray_contacts = 4 };

/* A ray keeps its ID across hits. A miss releases an active ID and clears valid
   without erasing id. Use id only when valid is set. On rejection the update copies
   k_physlib_contact_id_none to the withdrawn output slot while valid stays clear.
   Cleanup reads valid as a bool. */
struct s_physlib_multiray_contact_entry
{
	s_physlib_ray_contact_validity valid;
	char unused_byte;
	unsigned short id;
};

/* The agent indexes contacts in the same order as its rays. */
struct s_physlib_multiray_contact_array
{
	s_physlib_multiray_contact_entry *data;
	long size;
	long capacity;  /* The high bit marks storage the array does not own. */

	__forceinline s_physlib_multiray_contact_entry &operator[](int index)
	{
		return data[index];
	}
};

CHECK_SIZE(s_physlib_ray_contact_validity, 1);
CHECK_SIZE(s_physlib_multiray_contact_entry, 4);
CHECK_SIZE(s_physlib_multiray_contact_array, 0xc);

/* Casts each line segment of a multiray shape against the convex body.
   A ray hit can add one contact. Reversing the pair flips just the new normals. */
class c_physlib_multiray_update_view
{
public:
	char reference_header[sizeof(c_sized_reference_base)];  /* Virtual table, block size and reference count. */
	c_physlib_multiray_contact_owner *manager;
	s_physlib_multiray_contact_array entries;
	s_physlib_multiray_contact_entry inline_entries[k_physlib_inline_ray_contacts];

	void physlib_multiray_convex_agent_update(
		void const *multiray_body, void const *convex_body, void const *input, s_physlib_collision_output *collision_output);
	void physlib_convex_multiray_agent_update(
		void const *convex_body, void const *multiray_body, void const *input,
		s_physlib_collision_output *collision_output);
};

/* Updates the contacts of a sphere with the nearby children of a wrapped tree. The welder first
   gathers the hits on children that are triangles. It discards edge or vertex hits on or behind an
   equally close or closer contact's plane, or in front of it by no more than plane_tolerance from the
   collision settings. Penetrations deeper than 0.1 survive this test. The hits that remain keep their IDs
   or request new ones. The welder withdraws a hit if the manager refuses its ID.
   Misses and discarded hits give theirs back. Agents of other shapes report directly. */
class c_physlib_sphere_contact_welder
{
public:
	void physlib_sphere_welder_update_contacts(
		void const *sphere_body, void const *wrapper_body, void const *collision_input, s_physlib_collision_output *output);
	void physlib_reversed_sphere_welder_update(
		void const *wrapper_body, void const *sphere_body, void const *input,
		s_physlib_collision_output *collision_output);
};

/* Find closest points using the child placement in world space. With the wrapper second,
   the collector moves each hit to the other surface and reverses its normal. */
class c_physlib_transform_distance_view : public c_physlib_transform_child_view
{
public:
	void physlib_transform_agent_closest_points(
		void const *transform_body, void const *other_body, void const *input, void *collector);
	void physlib_transform_agent_closest_points_swapped(
		void const *other_body, void const *transform_body, void const *input, void *collector);
};

/* Reports the closest contact between a sphere and a rounded box. When the sphere's center is
   inside or on the unrounded box, the nearest face supplies the normal regardless of tolerance.
   Outside, the separation between the rounded surfaces must be at most the tolerance. */
class c_physlib_sphere_box_closest_view
{
public:
	void physlib_sphere_box_agent_closest(
		void const *sphere_body, void const *box_body, void const *input, void *collector);
};

/* Reports the point and normal of the closest contact between a capsule and a triangle if its
   separation is strictly below tolerance. The search gives two candidate contacts and the closer one
   counts. Ties select the second. */
class c_physlib_capsule_triangle_distance
{
public:
	void physlib_capsule_triangle_agent_closest(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector);
};

/* Refreshes the child list and asks each agent to append any contacts with the other body. */
class c_physlib_tree_contact_view : public c_physlib_part_agent_list
{
public:
	void physlib_tree_agent_collect_contacts(
		void const *other_body, void const *tree_body, void const *input, void *collision_output);
};

class c_physlib_sphere_box_contact_owner;

/* Updates the one contact of a sphere and a box and appends it to the collision output.
   The pair keeps one ID until a miss returns it to the owner. A miss or a refused
   ID removes the reserved point from the output list. */
class c_physlib_sphere_box_update
{
public:
	char reference_header[sizeof(c_sized_reference_base)];  /* Virtual table, block size and reference count. */
	c_physlib_sphere_box_contact_owner *owner;
	unsigned short id;  /* k_physlib_contact_id_none for no contact. */

	void physlib_sphere_box_agent_update(
		void const *sphere_body, void const *box_body, void const *input, void *collision_output);
};

/* Updates up to three contacts of a capsule and a triangle and appends the accepted points to the collision
   output.
   Each slot keeps its ID while separation stays below tolerance and releases it otherwise. */
class c_physlib_capsule_triangle_update
{
public:
	void physlib_capsule_triangle_agent_update(
		void const *capsule_body, void const *triangle_body, void const *input, void *output);
};

/* Updates the convex body's contacts with the wrapped tree. The welder filters hidden
   edge and vertex hits from convex and swept pair agents. Penetrations deeper than 0.1
   survive this test. The welder refreshes each such agent's manifold even when the
   new contact was hidden or the test missed. A manifold keeps up to four contact
   points between steps. Other agents report directly. */
class c_physlib_convex_contact_welder
{
public:
	void physlib_convex_welder_update_contacts(
		void const *convex_body, void const *wrapper_body, void const *input, void *collision_output);
	void physlib_reversed_convex_welder_update(
		void const *wrapper_body, void const *convex_body, void const *input,
		s_physlib_collision_output *collision_output);
};

/* Creates and returns the collision agent for this ordered pair of bodies. The input's dispatcher
   supplies the creation handler for the two shape types. The handler receives contact_manager. */
c_physlib_part_agent *__cdecl physlib_create_pair_agent(
	void const *first_body, void const *second_body, void const *input, void *contact_manager);

/* The agent of a pair of bodies, such as one child of a tree and the other body. The functions stand in
   the order of c_physlib_transform_agent (physlib_transform_agent.h). The two that nobody calls through this
   view take no arguments here. */
class c_physlib_part_agent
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
