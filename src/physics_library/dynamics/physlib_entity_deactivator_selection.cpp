// @flags /O2 /GL- /GX
// A deactivator decides when a body that has come to rest can sleep, so that the physics skips it.
// An entity can use the shared deactivator or have its own motion deactivator.
// The shared deactivator rejects both sleep tests. The motion deactivator tests changes in the entity's
// position and rotation to decide when it can sleep.

#include "physlib_reference.h"
#include "physlib_shared_deactivator.h"
#include "physlib_referenced_objects.h"
#include "physlib_motion_deactivator.h"

c_physlib_shared_deactivator g_physlib_shared_deactivator;

class c_physlib_entity_view;

// Both kinds of deactivator have these virtual functions. The empty slots stand for the four that they share with
// every named physics object, c_physlib_named_reference in physlib_named_reference.h.
class c_physlib_deactivator_type : public c_physlib_reference_counted
{
public:
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual s_physlib_deactivation_result strict_sleep_test(void const *body) const { return false; }
	virtual s_physlib_deactivation_result relaxed_sleep_test(void const *body) const { return false; }
	virtual long kind() { return 0; }
};

// Selects the shared deactivator or creates a motion deactivator for the entity.
// A matching or unknown kind leaves the selection unchanged.
// physlib_body_set_deactivator takes a reference for the entity, so this function releases the initial
// reference to the new motion deactivator.
// @retail 0x311690
void c_physlib_entity_deactivator_view::select_deactivator(long deactivator_kind)
{
	c_physlib_deactivator_type *current_deactivator = (c_physlib_deactivator_type *)deactivator;
	if (current_deactivator && current_deactivator->kind() == deactivator_kind)
	{
		return;
	}
	switch (deactivator_kind)
	{
	case c_physlib_shared_deactivator::_physlib_deactivator_kind_shared:
		g_physlib_shared_deactivator.reference_count++;
		if (deactivator)
		{
			physlib_reference_remove(deactivator);
		}
		deactivator = (c_physlib_reference_counted *)&g_physlib_shared_deactivator;
		break;
	case k_physlib_motion_deactivator_kind:
		{
			c_physlib_motion_deactivator *motion_deactivator =
				new c_physlib_motion_deactivator((c_physlib_entity_view *)this);
			physlib_body_set_deactivator((c_physlib_reference_counted *)motion_deactivator);
			physlib_reference_remove((c_physlib_reference_counted *)motion_deactivator);
		}
		break;
	}
}
