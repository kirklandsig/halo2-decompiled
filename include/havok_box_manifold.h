/* A pair of boxes keeps up to eight contacts from one collision step to the next.
   Each contact identifies the features that touch and the ID the contact manager assigned. */

#ifndef HAVOK_BOX_MANIFOLD_H
#define HAVOK_BOX_MANIFOLD_H

#include "havok_transform_agent.h"
#include "layout_checks.h"

enum { k_havok_box_manifold_capacity = 8 };

/* For a corner touching a face, first gives the face axis (0 to 2 on the first box, 3 to 5 on the
   second). Bits 4 to 6 of second select the other box's corner. Bit 11 is set when the offset from
   the first center to the second is negative along the face axis. For two edges, first has 0x4000
   set. Each word gives its box's edge axis in bits 0 to 3 and a corner in bits 4 to 6. */
struct s_havok_box_manifold_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short contact_id;
};

/* The shared normal points from the second box toward the first. The agent saves it in the first
   box's frame and can also keep it in the second's while at least two contacts remain. */
class c_havok_box_contact_manifold
{
public:
	char cached_normals[2 * sizeof(__m128)];
	s_havok_box_manifold_entry entries[k_havok_box_manifold_capacity];
	long face_contact_count;  /* Corners touching faces. */
	int count;
	bool is_full;  /* No more contacts needed. Four face contacts suffice. Removing one clears this. */

	c_havok_box_contact_manifold();
};

/* The query supplies the largest gap that still counts as touching. */
struct s_havok_box_pair_input
{
	long dispatcher;
	long filter;
	float tolerance;
};

class c_havok_box_contact_collector;
class c_havok_box_overlap_collector;

/* The dispatcher keeps this agent for a pair that can use the box tests. Its original table at
   0x412c90 shares the cast, body order and filter entries with c_shape_pair_queries. */
class c_havok_box_pair_agent : public c_havok_transform_agent_base
{
public:
	long field_c;
	c_havok_box_contact_manifold manifold;
	long field_6c;

	__forceinline c_havok_box_pair_agent(long manager) : c_havok_transform_agent_base(manager) {}

	/* Reports the pair within tolerance, including both rounding radii. */
	virtual void havok_box_box_agent_penetrations(
		s_havok_transform_agent_side const *first_side, s_havok_transform_agent_side const *second_side,
		s_havok_box_pair_input const *input, c_havok_box_overlap_collector *collector);

	/* Reports the deepest contact on the second box if the pair passes the overlap test
	   and the search finds touching features. */
	virtual void havok_box_box_agent_closest(
		s_havok_transform_agent_side const *first_side, s_havok_transform_agent_side const *second_side,
		s_havok_box_pair_input const *input, c_havok_box_contact_collector *collector);

	/* The optional start collector receives the closest starting contact if its separation
	   is below the input tolerance, even if the cast misses. */
	virtual void cast_pair(
		void const *first_side, void const *second_side, void const *input, void *collector,
		void *start_collector)
	{
		havok_pair_agent_linear_cast(first_side, second_side, input, collector, start_collector);
	}

	/* Refreshes the manifold and writes the contacts for this step. */
	virtual void havok_box_box_agent_update(
		s_havok_transform_agent_side const *first_side, s_havok_transform_agent_side const *second_side,
		s_havok_box_pair_input const *input, long contact_output);

	/* Returns all contact IDs to the manager and deletes the agent. */
	virtual void havok_box_box_agent_cleanup();
	virtual void is_swapped(bool *result) { *result = false; }
	virtual void update_filter(void const *first_side, void const *second_side, void const *input)
	{
		callback_ignore_three_arguments(first_side, second_side, input);
	}
};

CHECK_OFFSET(c_havok_box_pair_agent, manifold, 0x10);
CHECK_OFFSET(c_havok_box_pair_agent, manifold.entries, 0x30);
CHECK_OFFSET(c_havok_box_pair_agent, manifold.count, 0x64);
CHECK_SIZE(c_havok_box_pair_agent, 0x70);

#endif
