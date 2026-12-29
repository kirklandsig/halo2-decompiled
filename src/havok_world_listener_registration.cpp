// @flags /O2 /GL-
// The physics world registers listeners for island, contact and destruction events.
// An island is a group of bodies that wake and sleep together.
// The world also enables the contact threshold, which can reject new contacts below a separation limit.
// The world also removes constraints from their owning islands. A locked world queues
// the removal and delays notification until it processes the request.
#include "havok_boolean.h"
#include "contact_threshold_listener.h"
#include "havok_growable_array.h"
#include "havok_event_listeners.h"
#include "havok_world_view.h"
#include "havok_world_option.h"
#include "havok_world_membership_events.h"

class c_havok_constraint_owner_island
{
public:
	virtual void destructor_slot() {}
	virtual void havok_island_remove_constraint(void *entry) {}

	char unknown4[0x24 - 4];
	long island_index;
};

struct s_havok_constrained_body
{
	char unknown0[0x44];
	c_havok_constraint_owner_island *island;
};

struct s_havok_removable_constraint
{
	unsigned short unknown0[3];
	unsigned short reference_count;
	char unknown8[0xc - 8];
	s_havok_constrained_body *first_body;
	s_havok_constrained_body *second_body;
};

// This view of c_havok_world_constraint_removal_view in havok_constraint_manager.h tests the lock as a bool and
// appends to a typed list to match the original's code.
#define c_havok_constraint_removal_lock_view c_havok_world_constraint_removal_view
class c_havok_constraint_removal_lock_view
{
public:
	char unknown0[0xfc];
	s_havok_world_pointer_list pending_constraint_removals;
	char unknown108[0x12c - 0x108];
	// When the last contact point goes, the contact manager saves this byte in a long,
	// clears it to remove the constraint at once, then restores it.
	bool is_locked;

	hkBool havok_world_remove_constraint(void *constraint);
};
#undef c_havok_constraint_removal_lock_view

// Removes the constraint from its island and returns true. If the world is locked, it queues
// the removal and returns false. Listeners run before the owning island removes the constraint
// and possibly destroys it. The second body's island owns the constraint when the first body
// belongs to the fixed island.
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
	c_havok_constraint_owner_island *owner_island = entry->first_body->island;
	if (owner_island->island_index == NONE)
	{
		owner_island = entry->second_body->island;
	}
	havok_world_notify_constraint_removed((s_havok_event_listener_groups *)this, entry);
	owner_island->havok_island_remove_constraint(entry);
	result.m_bool = true;
	return result;
}

// Adds a listener for islands that wake or go to sleep. Island listeners hear about activation and
// deactivation before the individual bodies' listeners.
// @retail 0x30cab0
void c_havok_world::havok_world_add_island_listener(c_havok_island_listener *island_listener)
{
	island_activation_listeners.append(island_listener);
}

// Adds a listener for the contacts of all bodies. World listeners receive events when contact points
// appear or disappear and after contact processing.
// @retail 0x30caf0
void c_havok_world_contact_subscription::havok_world_add_contact_listener(void *contact_listener)
{
	contact_listeners.append(contact_listener);
}

// Adds a listener for the end of the world. Destruction listeners run after the last body leaves and
// before the world releases its collision system.
// @retail 0x30cb30
void c_havok_world_destruction_subscription::havok_world_add_destruction_listener(void *destruction_listener)
{
	destruction_listeners.append(destruction_listener);
}

// Turns the contact threshold on. The first call creates a listener that flags new contacts below the
// separation threshold for rejection. The option decides only whether the world registers the listener.
// Further calls have no effect until the test is disabled.
// @retail 0x30cb70
void c_havok_world::havok_world_enable_contact_threshold(s_havok_world_option registration)
{
	if (!is_contact_threshold_enabled)
	{
		is_contact_threshold_enabled = true;
		uses_threshold_listener = registration.is_enabled;
		threshold_listener = new c_havok_contact_threshold_listener;
		if (uses_threshold_listener)
		{
			// The contact list stores the interface eight bytes into the listener.
			contact_listeners.append(static_cast<c_havok_contact_event_interface *>(threshold_listener));
			is_listener_registered = true;
		}
		else
		{
			is_listener_registered = false;
		}
	}
}
