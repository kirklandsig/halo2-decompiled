/* All game objects share a listener for contacts and for bodies waking up or falling asleep. It also decides
   which pairs of bodies need a search for the time of first contact within a step. */

#ifndef HAVOK_COMPONENT_LISTENER_H
#define HAVOK_COMPONENT_LISTENER_H

#include "havok_boolean.h"
#include "havok_growable_array.h"
#include "havok_sized_reference.h"
#include "layout_checks.h"

class hkEntity;
struct s_havok_overlap_body;

class c_havok_entity_activity_listener
{
public:
	virtual ~c_havok_entity_activity_listener();
	virtual void on_entity_deactivated(hkEntity *entity) = 0;
	virtual void on_entity_activated(hkEntity *entity) = 0;
};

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
				(capacity & k_havok_array_capacity_mask) * sizeof(long), k_havok_array_block_tag);
	}
};

/* The listener as its pair filter calls it, through the listener's first virtual function table. The first
   three functions only stand for the listener's destructor, on_entity_deactivated and on_entity_activated. */
class c_havok_pair_test_target
{
public:
	virtual void destructor_slot() {}
	virtual void on_entity_deactivated_slot() {}
	virtual void on_entity_activated_slot() {}
	virtual bool test(void *first, void *second) { return false; }
};

// The physics world asks this filter whether a pair of bodies needs a search for the time of first contact
// within a step. The target gives the answer.
class c_havok_pair_filter_callback : public c_sized_reference_base
{
public:
	c_havok_pair_filter_callback() { target = NULL; }
	virtual hkBool test(void *first, void *second);
	c_havok_pair_test_target *target;
};

// on_contact_added and on_contact_removed take pointers to s_havok_contact_added_event and
// s_havok_contact_removal_event, respectively (havok_collision_listeners.cpp).
// on_contacts_updated takes a pointer to s_havok_contact_update_event (havok_components.h).
class c_havok_contact_listener
{
public:
	virtual void on_contact_added(void *event) = 0;
	virtual void on_contact_removed(void *event) = 0;
	virtual void on_contacts_updated(void *event) {}
};

// While active is set during a step, the listener adds each body that falls asleep to buffer.
// The release code reads this as s_havok_entity_release_queue. index marks the last entry
// released, or NONE before the first release.
class c_havok_component_listener : public c_havok_entity_activity_listener, public c_havok_contact_listener
{
public:
	c_havok_component_listener();
	s_havok_retained_entities buffer;
	long index;
	byte active;
	c_havok_pair_filter_callback pair_filter;
	virtual bool test(s_havok_overlap_body *first, s_havok_overlap_body *second);
	virtual void on_contact_added(void *event);
	virtual void on_contact_removed(void *event);
	virtual void on_contacts_updated(void *event);
	virtual void on_entity_deactivated(hkEntity *entity);
	virtual void on_entity_activated(hkEntity *entity);
};

CHECK_SIZE(c_havok_component_listener, 0x28);
CHECK_OFFSET(c_havok_component_listener, buffer, 0x8);
CHECK_OFFSET(c_havok_component_listener, pair_filter, 0x1c);

#endif
