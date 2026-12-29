/* The simple contact manager sends events for a pair of entities. The shorter of their two
   delays controls how often listeners receive updates while the contact persists. */

#ifndef PHYSLIB_SIMPLE_CONTACT_MANAGER_H
#define PHYSLIB_SIMPLE_CONTACT_MANAGER_H

#include "physlib_reference_base.h"
#include "physlib_event_listeners.h"
#include "physlib_body_motion_entity.h"
#include <string.h>

struct s_physlib_contact_point_plane;
struct s_physlib_contact_event_world;

/* The two bodies of a contact. An entity keeps its contact listeners where the world keeps its constraint
   listeners, so the world's record serves for both. The lists before that exist only on the world. An entity
   has its motion and its contact report delay there, visible through the rigid body view. */
typedef s_physlib_event_listener_groups s_physlib_contact_entity;

/* On removal the manager sends the contact ID and its two stored entities. */
struct s_physlib_contact_removed_payload
{
	unsigned short id;
	unsigned short unused;
	void *manager;
	s_physlib_contact_entity *a;
	s_physlib_contact_entity *b;
};

struct s_physlib_contact_entity_body;

/* A processing report carries the two bodies and this call's contact results. */
struct s_physlib_contact_processed_payload
{
	void *manager;
	s_physlib_contact_entity_body const *a;
	s_physlib_contact_entity_body const *b;
	void const *collision_output;
};

/* One side of a contact: a shape, its key and its placement. parent is the side that holds this shape as a child,
   or null for a root body.
   Follow parent to the root body before reading the broad phase fields and owning entity. */
struct s_physlib_contact_entity_body
{
	void const *shape;
	long key;
	long placement;
	s_physlib_contact_entity_body const *parent;
	long sweep_box_index;
	long object_id;
	long broadphase_type;
	long collision_filter;
	s_physlib_contact_entity *entity;
};

/* Notify listeners when a contact ends or the manager reports contact results.
   The world clears receiving_entity. Each entity then sets it for its own listeners. */
void __cdecl physlib_world_notify_contact_removed(s_physlib_contact_event_world *world,
	s_physlib_contact_event_header *event);
void __cdecl physlib_entity_notify_contact_removed(s_physlib_event_listener_groups *entity,
	s_physlib_contact_event_header *event);
void __cdecl physlib_world_notify_contacts_processed(s_physlib_contact_event_world *world,
	s_physlib_contact_event_header *event);
void __cdecl physlib_entity_notify_contacts_updated(s_physlib_event_listener_groups *entity,
	s_physlib_contact_event_header *event);

/* Return the number of processing calls to skip between reports. Zero reports every call. The body declares
   the delay as a signed short. Here it counts as unsigned, so the default of -1 is the longest delay, 65535,
   and two default delays give one report every 65536 calls. */
static __forceinline unsigned short physlib_contact_delay(s_physlib_contact_entity const *entity)
{
	/* Copying the bits into an unsigned short preserves the original load in each caller. */
	unsigned short value;
	memcpy(&value, &((c_physlib_rigid_body const *)entity)->contact_report_delay, sizeof(value));
	return value;
}

/* Free the manager block through the allocator using the size saved at allocation. */
void __cdecl physlib_contact_manager_free(c_physlib_reference_base *object);

/* One manager per pair. Send each event to the world before either entity. */
class c_physlib_simple_contact_manager : public c_physlib_reference_base
{
public:
	static void *operator new(unsigned int size)
	{
		c_physlib_reference_base *block = (c_physlib_reference_base *)
			g_physlib_block_allocator->allocate_block(size, k_physlib_contact_manager_memory_class);
		block->size_and_flags = (unsigned short)size;
		return block;
	}
	static void __cdecl operator delete(void *block)
	{
		physlib_contact_manager_free((c_physlib_reference_base *)block);
	}

	c_physlib_simple_contact_manager(s_physlib_contact_event_world *owner,
		s_physlib_contact_entity *first, s_physlib_contact_entity *second)
		: c_physlib_reference_base(count_untouched)
	{
		/* The delay is read before the fields are set to match the original's code. */
		unsigned short delay = physlib_contact_delay(second);
		if (physlib_contact_delay(first) < delay)
			delay = physlib_contact_delay(first);
		world = owner;
		a = first;
		b = second;
		remaining = delay + 1;
	}
	s_physlib_contact_event_world *world;
	s_physlib_contact_entity *a;
	s_physlib_contact_entity *b;
	long remaining; /* Calls until the next processing report, starting at the shorter delay plus one. */

	/* Report the two contact bodies and the speed of B relative to A along the normal.
	   All listeners share one temporary copy of the point. Return contact ID zero. */
	virtual unsigned short add(s_physlib_contact_entity_body const *first, s_physlib_contact_entity_body const *second,
		void const *unused_input, s_physlib_contact_point_plane const *point);

	/* Report removal immediately, regardless of the countdown. */
	virtual void remove(unsigned short id);

	/* Report the pair when the countdown expires and restart with the current delays.
	   The caller must supply the two root bodies. */
	virtual void processed(s_physlib_contact_entity_body const *first, s_physlib_contact_entity_body const *second,
		void const *unused_input, void const *collision_output);

	/* Destroy this manager. */
	virtual void cleanup();

	/* This manager only reports contacts. Both tests return zero and time of impact processing does nothing. */
	virtual long reserve(void *) { return 0; }
	virtual long has_toi(void *) { return 0; }
	virtual void process_toi(void *) {}
};

#endif
