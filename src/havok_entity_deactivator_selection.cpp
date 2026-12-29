// @flags /O2 /GL- /GX
// A deactivator decides when a body that has come to rest can sleep, so that the physics skips it.
// An entity can use the shared deactivator or have its own motion deactivator.
// The shared deactivator rejects both sleep tests. The motion deactivator tests changes in the entity's
// position and rotation to decide when it can sleep.

#include "havok_reference.h"
#include "havok_shared_deactivator.h"
#include "havok_referenced_objects.h"
#include "havok_motion_deactivator.h"

c_havok_shared_deactivator g_havok_shared_deactivator;

class hkEntity;

// Both kinds of deactivator have these virtual functions. The empty slots stand for the four that they share with
// every named physics object, c_havok_named_reference in havok_named_reference.h.
class c_havok_deactivator_type : public c_havok_reference_counted
{
public:
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual s_havok_deactivation_result strict_sleep_test(void const *body) const { return false; }
	virtual s_havok_deactivation_result relaxed_sleep_test(void const *body) const { return false; }
	virtual long kind() { return 0; }
};

// Selects the shared deactivator or creates a motion deactivator for the entity.
// A matching or unknown kind leaves the selection unchanged.
// havok_body_set_deactivator takes a reference for the entity, so this function releases the initial
// reference to the new motion deactivator.
// @retail 0x311690
void c_havok_entity_deactivator_view::select_deactivator(long deactivator_kind)
{
	c_havok_deactivator_type *current_deactivator = (c_havok_deactivator_type *)deactivator;
	if (current_deactivator && current_deactivator->kind() == deactivator_kind)
	{
		return;
	}
	switch (deactivator_kind)
	{
	case c_havok_shared_deactivator::_havok_deactivator_kind_shared:
		g_havok_shared_deactivator.reference_count++;
		if (deactivator)
		{
			havok_reference_remove(deactivator);
		}
		deactivator = (c_havok_reference_counted *)&g_havok_shared_deactivator;
		break;
	case k_havok_motion_deactivator_kind:
		{
			c_havok_motion_deactivator *motion_deactivator = new c_havok_motion_deactivator((hkEntity *)this);
			havok_body_set_deactivator((c_havok_reference_counted *)motion_deactivator);
			havok_reference_remove((c_havok_reference_counted *)motion_deactivator);
		}
		break;
	}
}
