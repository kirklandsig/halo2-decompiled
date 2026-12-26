// @flags /O2 /GL-
// Disabling the contact threshold frees the world's listener.
#include "havok_referenced_objects.h"
#include "havok_reference.h"

class c_havok_world_contact_listener
{
public:
	virtual void slot_0() {}
};

class c_havok_world_contact_unsubscription
{
public:
	void havok_world_remove_contact_listener(c_havok_world_contact_listener *listener);
};

class c_havok_owned_contact_listener : public c_havok_referenced_object, public c_havok_world_contact_listener
{
};

class s_havok_world_settings;
class s_havok_world_option;

class c_havok_world
{
public:
	char unknown0[0x23e];
	char is_contact_threshold_enabled;
	char uses_threshold_listener;
	bool is_listener_registered;
	char unknown241[0x13];
	c_havok_owned_contact_listener *contact_threshold_listener;

	void havok_world_disable_contact_threshold();
};

// The world can create the listener without registering it. Only a registered listener has
// a slot in the contact list to clear before deletion.
// @retail 0x30c500
void c_havok_world::havok_world_disable_contact_threshold()
{
	if (is_contact_threshold_enabled == 1)
	{
		is_contact_threshold_enabled = 0;
		if (is_listener_registered)
		{
			((c_havok_world_contact_unsubscription *)this)->havok_world_remove_contact_listener(contact_threshold_listener);
			is_listener_registered = false;
		}
		delete contact_threshold_listener;
		contact_threshold_listener = 0;
	}
}
