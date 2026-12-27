// @flags /O2 /GL-
// Turns off the contact threshold, the test that rejects new contacts whose signed separation falls
// below a limit, and frees the world's listener for it.
#include "havok_referenced_objects.h"
#include "havok_reference.h"
#include "havok_world_view.h"

class c_havok_world_contact_listener
{
public:
	virtual void contact_added_slot() {}
};

// The listener's two parts: the reference-counted base at the start of the object and, eight bytes
// into it, the interface that the world's contact list stores.
class c_havok_owned_contact_listener : public c_havok_referenced_object, public c_havok_world_contact_listener
{
};

// Turns the contact threshold off and deletes its listener. The world can create the listener without
// registering it. Only a registered listener has a slot in the contact list to clear before deletion.
// The removal passes the contact interface, since the list stores its address. The deletion goes
// through the reference-counted base, which holds the size of the block.
// @retail 0x30c500
void c_havok_world::havok_world_disable_contact_threshold()
{
	if (is_contact_threshold_enabled == 1)
	{
		is_contact_threshold_enabled = 0;
		if (is_listener_registered)
		{
			((c_havok_world_contact_unsubscription *)this)->havok_world_remove_contact_listener(owned_threshold_listener);
			is_listener_registered = false;
		}
		delete owned_threshold_listener;
		owned_threshold_listener = 0;
	}
}
