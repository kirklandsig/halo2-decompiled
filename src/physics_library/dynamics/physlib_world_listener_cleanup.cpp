// @flags /O2 /GL-
// Turns off the contact threshold, the test that rejects new contacts whose signed separation falls
// below a limit, and frees the world's listener for it.
#include "physlib_referenced_objects.h"
#include "physlib_reference.h"
#include "physlib_world_view.h"

class c_physlib_world_contact_listener
{
public:
	virtual void contact_added_slot() {}
};

// The listener's two parts: the reference-counted base at the start of the object and, eight bytes
// into it, the interface that the world's contact list stores.
class c_physlib_owned_contact_listener : public c_physlib_referenced_object, public c_physlib_world_contact_listener
{
};

// Turns the contact threshold off and deletes its listener. The world can create the listener without
// registering it. Only a registered listener has a slot in the contact list to clear before deletion.
// The removal passes the contact interface, since the list stores its address. The deletion goes
// through the reference-counted base, which holds the size of the block.
// @retail 0x30c500
void c_physlib_world::physlib_world_disable_contact_threshold()
{
	if (is_contact_threshold_enabled == 1)
	{
		is_contact_threshold_enabled = 0;
		if (is_listener_registered)
		{
			((c_physlib_world_contact_unsubscription *)this)->physlib_world_remove_contact_listener(owned_threshold_listener);
			is_listener_registered = false;
		}
		delete owned_threshold_listener;
		owned_threshold_listener = 0;
	}
}
