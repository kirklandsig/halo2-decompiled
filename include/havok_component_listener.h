/* All game objects share a listener for contacts and for bodies waking up or falling asleep. */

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

class c_havok_pair_test_target
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual bool test(void *first, void *second) { return false; }
};

// The target decides which pairs need a search for the time of first contact within a step.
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

// While active is set during a step, the listener collects bodies that fall asleep in buffer.
// The release code reads this as s_havok_entity_release_queue. Its index marks the last body released.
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

CHECK_SIZE(c_havok_component_listener, 0x28);
CHECK_OFFSET(c_havok_component_listener, buffer, 0x8);
CHECK_OFFSET(c_havok_component_listener, reference, 0x1c);

#endif
