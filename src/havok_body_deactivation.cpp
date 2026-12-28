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
#include "physics_allocator.h"
#include "havok_motion_deactivator.h"
#include "vehicles.h"
#include "biped_airborne_walker.h"
#include "unit_record.h"

// Gives a deactivator's block back to Havok's allocator with the size stored in its header.
// @retail 0x1d8dd0
void __cdecl havok_deactivator_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block,
		((s_havok_block_header *)block)->allocation_size, k_havok_deactivator_tag);
}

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

// @retail 0x1d19d0 deleting c_havok_object_deactivator

// Constructs a motion deactivator for a game object's rigid body.
// It reads the body's index in its component from the entity's properties.
// @retail 0x1d1820
c_havok_object_deactivator::c_havok_object_deactivator(hkEntity *entity, long owner_object_index)
	: c_havok_motion_deactivator(entity), object_index(owner_object_index)
{
	// Written this way to match the original's code.
	(void)&owner_object_index;
	rigid_body_index = havok_entity_property_get(entity, HAVOK_PROPERTY_RIGID_BODY_INDEX);
}

// Returns true if the game requires the body to stay awake.
// A moving surface, such as a conveyor, can prevent sleep if no surface at rest supports the body too.
// An airborne walker or active vehicle controls designated by the vehicle definition can also prevent sleep.
// An active biped ragdoll bypasses all these overrides.
// @retail 0x1d1910
char havok_body_has_sleep_override(c_havok_object_deactivator *deactivator)
{
	long owner_object_index = deactivator->object_index;
	s_object_header_datum *object_header = &((s_object_header_datum *)g_object_headers->data)[owner_object_index & k_object_pool_index_mask];
	s_object_common_datum *object = object_header->object;
	s_havok_component *component = havok_component_get(object->havok_component_index);
	bool moving_surface_without_support = component->rigid_bodies.data[deactivator->rigid_body_index].surface_velocity_mode == _surface_velocity_direct;
	char result = false;
	switch (object_header->type)
	{
	case _object_kind_biped:
		if (((s_biped_record *)object)->ragdoll_mode == _ragdoll_active)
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

// Returns true if the tighter motion limits allow sleep and no game override keeps the body awake.
// An override skips the motion test.
// @retail 0x1d1870
s_havok_sleep_test_result c_havok_object_deactivator::havok_body_can_sleep_strict(void *body)
{
	return havok_body_has_sleep_override(this) ?
		s_havok_sleep_test_result(false) :
		c_havok_motion_deactivator::havok_body_can_sleep_strict(body);
}

// Returns true if the looser motion limits allow sleep and no game override keeps the body awake.
// An override skips the motion test.
// @retail 0x1d18c0
s_havok_sleep_test_result c_havok_object_deactivator::havok_body_can_sleep_relaxed(void *body)
{
	return havok_body_has_sleep_override(this) ?
		s_havok_sleep_test_result(false) :
		c_havok_motion_deactivator::havok_body_can_sleep_relaxed(body);
}
