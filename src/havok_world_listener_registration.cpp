// @flags /O2 /GL-
// The physics world registers listeners for island, contact and destruction events.
// Its lock also determines when listeners hear about constraint removals.
#include "havok_boolean.h"
#include "contact_threshold_listener.h"
#include "havok_growable_array.h"
#include "havok_event_listeners.h"
#include "havok_world_membership_events.h"

HAVOK_GROWABLE_ARRAY(s_havok_world_pointer_list, void *);

class c_havok_constraint_owner_island
{
public:
	virtual void slot_0() {}
	virtual void slot_1(void *entry) {}

	char unknown4[0x24 - 4];
	long island_index;
};

struct s_havok_constrained_body
{
	char unknown0[0x44];
	c_havok_constraint_owner_island *handler;
};

struct s_havok_removable_constraint
{
	unsigned short unknown0[3];
	unsigned short reference_count;
	char unknown8[0xc - 8];
	s_havok_constrained_body *first_body;
	s_havok_constrained_body *second_body;
};

class c_havok_world_constraint_removal_view
{
public:
	char unknown0[0xfc];
	s_havok_world_pointer_list pending_constraint_removals;
	char unknown108[0x12c - 0x108];
	// The contact manager saves this byte in a long and restores it after removal.
	bool is_locked;

	hkBool havok_world_remove_constraint(void *constraint);
};

// A locked world retains the constraint for later removal and returns false. Otherwise listeners
// run before the owning island removes the constraint and possibly destroys it. The second body's
// island owns the constraint when the first body belongs to the fixed island (index -1).
// @retail 0x30ca30
hkBool c_havok_world_constraint_removal_view::havok_world_remove_constraint(void *constraint)
{
	hkBool result;
	s_havok_removable_constraint *entry = (s_havok_removable_constraint *)constraint;
	if (is_locked == true)
	{
		pending_constraint_removals.append(entry);
		entry->reference_count++;
		result.m_bool = false;
		return result;
	}
	c_havok_constraint_owner_island *owner_island = entry->first_body->handler;
	if (owner_island->island_index == NONE)
	{
		owner_island = entry->second_body->handler;
	}
	havok_world_notify_constraint_removed((s_havok_event_listener_groups *)this, entry);
	owner_island->slot_1(entry);
	result.m_bool = true;
	return result;
}

class c_havok_island_listener;

HAVOK_GROWABLE_ARRAY(s_havok_world_callback_array, c_havok_island_listener *);

// The world receives the registration option as a single byte passed by value.
struct s_havok_world_option
{
	byte is_enabled;
};

class c_havok_world
{
public:
	char unknown0[0x78];
	s_havok_world_callback_array interfaces;
	char unknown84[0xb4 - 0x84];
	s_havok_world_pointer_list listeners;
	char unknownc0[0x23e - 0xc0];
	bool started;
	byte uses_threshold_listener;
	bool listener_added;
	char unknown241[0x254 - 0x241];
	c_havok_contact_threshold_listener *listener;

	void havok_world_add_island_listener(c_havok_island_listener *island_listener);
	void havok_world_enable_contact_threshold(s_havok_world_option registration);
};

// Island listeners hear about activation and deactivation before the individual bodies' listeners.
// @retail 0x30cab0
void c_havok_world::havok_world_add_island_listener(c_havok_island_listener *island_listener)
{
	interfaces.append(island_listener);
}

class c_havok_world_contact_subscription
{
public:
	char unknown0[0xb4];
	s_havok_world_pointer_list pointers;

	void havok_world_add_contact_listener(void *pointer);
};

// World listeners receive events when contact points appear or disappear and after contact processing.
// @retail 0x30caf0
void c_havok_world_contact_subscription::havok_world_add_contact_listener(void *contact_listener)
{
	pointers.append(contact_listener);
}

class c_havok_boundary_world_view
{
public:
	char unknown0[0x6c];
	s_havok_world_pointer_list pointers;

	void havok_world_add_destruction_listener(void *destruction_listener);
};

// Destruction listeners run after the last body leaves and before the world releases its collision system.
// @retail 0x30cb30
void c_havok_boundary_world_view::havok_world_add_destruction_listener(void *destruction_listener)
{
	pointers.append(destruction_listener);
}

// The first call creates a listener that flags new contacts below the separation threshold for rejection.
// The option controls registration only. Further calls have no effect until the test is disabled.
// @retail 0x30cb70
void c_havok_world::havok_world_enable_contact_threshold(s_havok_world_option registration)
{
	if (!started)
	{
		started = true;
		uses_threshold_listener = registration.is_enabled;
		listener = new c_havok_contact_threshold_listener;
		if (uses_threshold_listener)
		{
			// The contact list stores the interface eight bytes into the listener.
			listeners.append(static_cast<c_havok_contact_event_interface *>(listener));
			listener_added = true;
		}
		else
		{
			listener_added = false;
		}
	}
}
