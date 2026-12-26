// @flags /O2 /Gr
// When the rigid bodies of game objects may come to rest. The deactivator here adds the game's own reasons
// to stay awake to Havok's motion tests. The file also sets a body's deactivator. Havok is a third-party physics library.
#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "havok_reference.h"
#include "havok_components.h"
#include "havok_object_base.h"
#include "havok_motion_deactivator.h"
#include "vehicles.h"
#include "biped_airborne_walker.h"
#include "unit_record.h"

enum
{
	_havok_memory_tag_deactivator = 0x26,
	_surface_velocity_mode_unsupported = 1,
	_biped_ragdoll_active = 1
};

struct s_havok_deactivator_allocation
{
	long field_0;
	word allocation_size;
};

// Gives a deactivator's block back to Havok's allocator with the size stored in its header.
// @retail 0x1d8dd0
void __cdecl havok_deactivator_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block,
		((s_havok_deactivator_allocation *)block)->allocation_size, _havok_memory_tag_deactivator);
}

struct s_havok_body_deactivator_slot
{
	byte field_0[0x54];
	c_havok_reference_counted *deactivator;
	void havok_body_set_deactivator(c_havok_reference_counted *new_deactivator);
};

// Retains the new deactivator, releases the previous one and stores the new reference on the body.
// @retail 0x1d8df0
void s_havok_body_deactivator_slot::havok_body_set_deactivator(c_havok_reference_counted *new_deactivator)
{
	if (new_deactivator)
		++new_deactivator->reference_count;
	if (deactivator)
		havok_reference_remove(deactivator);
	deactivator = new_deactivator;
}

// The deactivator of a rigid body that belongs to a game object. rigid_body_index is the body's place among
// the rigid bodies of the object's component.
class c_havok_object_deactivator : public c_havok_motion_deactivator
{
public:
	long object_index;
	long rigid_body_index;
	c_havok_object_deactivator(hkEntity *entity, long owner_object_index);
	virtual s_havok_sleep_test_result havok_body_can_sleep_strict(void *body);
	virtual s_havok_sleep_test_result havok_body_can_sleep_relaxed(void *body);
	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block,
			((c_havok_object_deactivator *)block)->size_and_flags, _havok_memory_tag_deactivator);
	}
};

// @retail 0x1d19d0 deleting c_havok_object_deactivator

// Reads the body's index in its component from the entity's properties.
// @retail 0x1d1820
c_havok_object_deactivator::c_havok_object_deactivator(hkEntity *entity, long owner_object_index)
	: c_havok_motion_deactivator(entity), object_index(owner_object_index)
{
	// Written this way to match the original's code.
	(void)&owner_object_index;
	rigid_body_index = havok_entity_property_get(entity, HAVOK_PROPERTY_RIGID_BODY_INDEX);
}

struct s_havok_deactivation_object_header
{
	short field_0;
	byte field_2;
	byte object_kind;
	long field_4;
	byte *owner_datum;
};

// A moving surface keeps the body awake only without other support. An airborne walker or a vehicle
// with active controls also stays awake. An active biped ragdoll bypasses all these overrides.
// @retail 0x1d1910
char havok_body_has_sleep_override(c_havok_object_deactivator *deactivator)
{
	long owner_object_index = deactivator->object_index;
	s_havok_deactivation_object_header *object_header = &((s_havok_deactivation_object_header *)g_object_headers->data)[owner_object_index & 0xffff];
	s_object_common_datum *object = (s_object_common_datum *)object_header->owner_datum;
	s_havok_component *component = havok_component_get(object->havok_component_index);
	bool moving_surface_without_support = component->rigid_bodies.data[deactivator->rigid_body_index].surface_velocity_mode == _surface_velocity_mode_unsupported;
	char result = false;
	switch (object_header->object_kind)
	{
	case _object_kind_biped:
		if (((s_biped_record *)object)->ragdoll_mode == _biped_ragdoll_active)
			break;
		result = moving_surface_without_support || biped_walker_is_airborne(owner_object_index);
		break;
	case _object_kind_vehicle:
		result = moving_surface_without_support || vehicle_has_active_controls(owner_object_index);
		break;
	default:
		result = moving_surface_without_support;
		break;
	}
	return result;
}

// Checks pose changes against the tighter motion limits unless an override keeps the body awake.
// @retail 0x1d1870
s_havok_sleep_test_result c_havok_object_deactivator::havok_body_can_sleep_strict(void *body)
{
	return havok_body_has_sleep_override(this) ?
		s_havok_sleep_test_result(false) :
		c_havok_motion_deactivator::havok_body_can_sleep_strict(body);
}

// Checks pose changes against the looser motion limits unless an override keeps the body awake.
// @retail 0x1d18c0
s_havok_sleep_test_result c_havok_object_deactivator::havok_body_can_sleep_relaxed(void *body)
{
	return havok_body_has_sleep_override(this) ?
		s_havok_sleep_test_result(false) :
		c_havok_motion_deactivator::havok_body_can_sleep_relaxed(body);
}
