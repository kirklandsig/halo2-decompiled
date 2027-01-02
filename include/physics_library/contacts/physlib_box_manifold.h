/* The collision agent for a pair of boxes keeps up to eight contacts from one collision step
   to the next. This set of contacts is the manifold. Each contact identifies the features
   that touch and the ID the contact manager assigned. The agent tests whether the shared
   normal still holds. It prunes by alignment only with both normals cached. */

#ifndef PHYSLIB_BOX_MANIFOLD_H
#define PHYSLIB_BOX_MANIFOLD_H

#include "physlib_box_manifold_entry.h"
#include "physlib_transform_agent.h"
#include "physlib_query_transform.h"
#include "layout_checks.h"

/* The shared normal points from the second box toward the first. The agent saves it in the first
   box's frame and can also keep it in the second's while at least two contacts remain.
   physlib_box_compute_contact keeps a temporary manifold on the stack for one search. It ends at
   the last flag without padding to match the original's code. */
#pragma pack(push, 1)
class c_physlib_box_contact_manifold
{
public:
	union
	{
		char cached_normals[2 * sizeof(__m128)];
		struct
		{
			float normal[4];
			float local_normal[4];
		};
	};
	s_physlib_box_manifold_entry entries[k_physlib_box_manifold_capacity];
	long face_contact_count;  /* Corners touching faces. */
	int count;
	bool is_full;  /* No more contacts needed. Four face contacts suffice. Removing one clears this. */
	bool has_second_normal;  /* local_normal holds the normal in the second box's frame. */

	c_physlib_box_contact_manifold();
	void remove(int index, long first_body, long second_body);
};
#pragma pack(pop)

CHECK_OFFSET(c_physlib_box_contact_manifold, local_normal, 0x10);
CHECK_OFFSET(c_physlib_box_contact_manifold, entries, 0x20);
CHECK_OFFSET(c_physlib_box_contact_manifold, count, 0x54);
CHECK_SIZE(c_physlib_box_contact_manifold, 0x5a);

/* The normal test writes one byte. The caller reserves four to match the original's code. */
struct s_physlib_normal_refresh_result
{
	bool value;
	char unknown1[3];

	s_physlib_normal_refresh_result(bool value_)
	{
		value = value_;
	}
};

CHECK_SIZE(s_physlib_normal_refresh_result, 4);

struct s_physlib_box_normal_cache;

/* Tests whether the pair needs a new shared normal. This is a view of c_physlib_box_box_query
   in physlib_box_pair_query.h. relative_transform places the second
   box in the first box's frame. The test returns true and clears has_second_normal
   if fewer than two contacts remain. Otherwise it saves the normal in the second
   box's frame if needed and turns it back into the first box's frame. It returns
   true if the dot product with the first box's saved normal is below 0.98. */
class c_physlib_box_normal_test
{
public:
	char query_before_relative_transform[0x70];
	c_query_transform relative_transform;

	s_physlib_normal_refresh_result physlib_box_is_normal_stale(s_physlib_box_normal_cache *normal_cache);
};

/* The contact manager gives each contact an ID and takes the ID back when the contact ends. The box routines
   that use this view call only release_id. The two methods before it hold the places of the destructor and of
   add_contact, without their signatures. */
class c_physlib_box_contact_owner
{
public:
	virtual void destructor_slot() {}
	virtual void add_contact_slot() {}
	virtual void release_id(unsigned short id) {}
};

struct s_physlib_box_contact_buffer;

/* Drops the contacts whose normals disagree with the manifold's normal. This is a view of
   c_physlib_box_box_query in physlib_box_pair_query.h. first_transform places the first box in the
   world. relative_transform places the second box in the first box's frame. */
class c_physlib_box_manifold_refresher
{
public:
	long first_body;
	long second_body;
	long collision_input;
	c_physlib_box_contact_owner *contact_manager;
	s_physlib_box_contact_buffer **contact_output;
	c_query_transform const *first_transform;
	char second_transform_extents_and_limits[0x58];
	c_query_transform relative_transform;

	void physlib_box_prune_misaligned_contacts(c_physlib_box_contact_manifold *manifold);
};

CHECK_OFFSET(c_physlib_box_normal_test, relative_transform, 0x70);
CHECK_OFFSET(c_physlib_box_manifold_refresher, relative_transform, 0x70);

/* The query supplies the largest gap that still counts as touching. */
struct s_physlib_box_pair_input
{
	long dispatcher;
	long filter;
	float tolerance;
};

class c_physlib_box_contact_collector;
class c_physlib_box_overlap_collector;

/* physlib_box_box_agent_create returns this agent when both boxes are thick enough for the box tests.
   The agent keeps the pair's manifold between collision steps. Its original table at
   0x412c90 shares the cast, body order and filter entries with c_shape_pair_queries. */
class c_physlib_box_pair_agent : public c_physlib_transform_agent_base
{
public:
	/* The methods here give no meaning to the words on either side of the manifold. */
	long unknown0c;
	c_physlib_box_contact_manifold manifold;
	long unknown6c;

	__forceinline c_physlib_box_pair_agent(long manager) : c_physlib_transform_agent_base(manager) {}

	/* Reports the pair within tolerance, including both rounding radii. */
	virtual void physlib_box_box_agent_penetrations(
		s_physlib_transform_agent_side const *first_side, s_physlib_transform_agent_side const *second_side,
		s_physlib_box_pair_input const *input, c_physlib_box_overlap_collector *collector);

	/* Reports one contact on the second box if the pair passes the overlap test
	   and the search finds touching features. */
	virtual void physlib_box_box_agent_closest(
		s_physlib_transform_agent_side const *first_side, s_physlib_transform_agent_side const *second_side,
		s_physlib_box_pair_input const *input, c_physlib_box_contact_collector *collector);

	/* Sweeps the first box along the input direction and reports a hit to the collector.
	   The optional start collector receives the closest starting contact if its separation
	   is below the input tolerance, even if the cast misses. */
	virtual void cast_pair(
		void const *first_side, void const *second_side, void const *input, void *collector,
		void *start_collector)
	{
		physlib_pair_agent_linear_cast(first_side, second_side, input, collector, start_collector);
	}

	/* Refreshes the manifold and writes the contacts for this step. */
	virtual void physlib_box_box_agent_update(
		s_physlib_transform_agent_side const *first_side, s_physlib_transform_agent_side const *second_side,
		s_physlib_box_pair_input const *input, long contact_output);

	/* Releases each saved contact ID through the contact manager and deletes the agent. */
	virtual void physlib_box_box_agent_cleanup();
	virtual void is_swapped(bool *result) { *result = false; }
	virtual void update_filter(void const *first_side, void const *second_side, void const *input)
	{
		ignore_filter_change(first_side, second_side, input);
	}
};

CHECK_OFFSET(c_physlib_box_pair_agent, manifold, 0x10);
CHECK_OFFSET(c_physlib_box_pair_agent, manifold.entries, 0x30);
CHECK_OFFSET(c_physlib_box_pair_agent, manifold.count, 0x64);
CHECK_OFFSET(c_physlib_box_pair_agent, manifold.has_second_normal, 0x69);
CHECK_OFFSET(c_physlib_box_pair_agent, unknown6c, 0x6c);
CHECK_SIZE(c_physlib_box_pair_agent, 0x70);

#endif
