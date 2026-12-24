// @flags /O2 /GL-
// Havok (third-party physics library): objects that add an entry to one of
// their lists; one of them, while it is not collecting, hands the entry to its
// listeners and to the handler of the entry's owner instead.
#include "contact_threshold_listener.h"
#include "havok_growable_array.h"
#include "havok_event_listeners.h"

class hkBool
{
public:
	hkBool() {}

	char m_bool;
};

void __cdecl havok_world_notify_constraint_removed(s_havok_event_listener_groups *world, void *event);

ELEMENTS_2D91D0(s_havok_world_pointer_list, void *);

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

class c_havok_component_removal_view
{
public:
	char unknown0[0xfc];
	s_havok_world_pointer_list collected;
	char unknown108[0x12c - 0x108];
	bool holding_entries;

	hkBool havok_world_remove_constraint(void *arg_0);
};

// Removes a constraint and notifies listeners, or queues it and returns false while the world is locked.
// @retail 0x30ca30
hkBool c_havok_component_removal_view::havok_world_remove_constraint(void *arg_0)
{
	hkBool result;
	s_havok_removable_constraint *entry = (s_havok_removable_constraint *)arg_0;
	if (holding_entries == true)
	{
		collected.append(entry);
		entry->reference_count++;
		result.m_bool = false;
		return result;
	}
	c_havok_constraint_owner_island *handler = entry->first_body->handler;
	if (handler->island_index == -1)
	{
		handler = entry->second_body->handler;
	}
	havok_world_notify_constraint_removed((s_havok_event_listener_groups *)this, entry);
	handler->slot_1(entry);
	result.m_bool = true;
	return result;
}

class c_havok_island_listener;

ELEMENTS_2D91D0(s_havok_world_callback_array, c_havok_island_listener *);

// a one-byte switch passed by value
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
	byte listening;
	bool listener_added;
	char unknown241[0x254 - 0x241];
	c_havok_contact_threshold_listener *listener;

	void havok_world_add_island_listener(c_havok_island_listener *arg_0);
	void havok_world_enable_contact_threshold(s_havok_world_option arg_0);
};

// Adds a world listener for island activation and deactivation.
// @retail 0x30cab0
void c_havok_world::havok_world_add_island_listener(c_havok_island_listener *arg_0)
{
	interfaces.append(arg_0);
}

class c_havok_world_contact_subscription
{
public:
	char unknown0[0xb4];
	s_havok_world_pointer_list pointers;

	void havok_world_add_contact_listener(void *pointer);
};

// Adds a listener for contact creation, removal and updates across the world.
// @retail 0x30caf0
void c_havok_world_contact_subscription::havok_world_add_contact_listener(void *pointer)
{
	pointers.append(pointer);
}

class c_havok_boundary_world_view
{
public:
	char unknown0[0x6c];
	s_havok_world_pointer_list pointers;

	void havok_world_add_destruction_listener(void *arg_0);
};

// Adds a listener to be notified when the world is destroyed.
// @retail 0x30cb30
void c_havok_boundary_world_view::havok_world_add_destruction_listener(void *arg_0)
{
	pointers.append(arg_0);
}

// the first call makes the listener, and adds it to the listeners when
// the switch says so
// @retail 0x30cb70
void c_havok_world::havok_world_enable_contact_threshold(s_havok_world_option arg_0)
{
	if (!started)
	{
		started = true;
		listening = arg_0.is_enabled;
		listener = new c_havok_contact_threshold_listener;
		if (listening)
		{
			listeners.append(static_cast<c_havok_contact_event_interface *>(listener));
			listener_added = true;
		}
		else
		{
			listener_added = false;
		}
	}
}
