#ifndef HAVOK_MOTION_DEACTIVATOR_H
#define HAVOK_MOTION_DEACTIVATOR_H

#include "havok_constraint_dependencies.h"
#include "havok_named_reference.h"
#include "havok_deactivator_description.h"

// Each sleep test measures motion from its own reference pose and updates that pose only on failure.

void __cdecl havok_deactivator_free(void *block);

struct s_havok_deactivation_settings : s_havok_shared_deactivator_description
{
	long radius_squared;
	real strict_distance_limit, strict_angle_limit, relaxed_distance_limit, relaxed_angle_limit;
	s_havok_deactivation_settings();
};

struct s_havok_sleep_test_result
{
	char can_sleep;
	s_havok_sleep_test_result() {}
	s_havok_sleep_test_result(bool value) : can_sleep(value) {}
};
class hkEntity;
class c_havok_deactivation_shape;

// The counted base handles name lookup and cleanup in the shared registry.
typedef c_havok_named_reference c_havok_deactivator_base;

// The two sleep tests and the kind follow the five virtual functions of the reference object.
// The vectors require 16-byte alignment. With eight more bytes in c_havok_object_deactivator,
// havok_component_add_to_world allocates 0x70 bytes for the complete object.
class c_havok_motion_deactivator : public c_havok_deactivator_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x26, void, havok_deactivator_free)
	float radius_squared;
	byte unknown0c[4];
	__m128 strict_position, strict_rotation, relaxed_position, relaxed_rotation;
	float strict_distance_limit, strict_angle_limit, relaxed_distance_limit, relaxed_angle_limit;
	c_havok_motion_deactivator(hkEntity *entity);
	c_havok_motion_deactivator(s_havok_deactivation_settings const *description);
	virtual void *get_type_descriptor();
	virtual s_havok_sleep_test_result havok_body_can_sleep_strict(void *body);
	virtual s_havok_sleep_test_result havok_body_can_sleep_relaxed(void *body);
	virtual long kind() { return 2; }
	float update_radius_squared(c_havok_deactivation_shape const *shape);
	void export_description(s_havok_deactivation_settings *description) const;
	void import_description(s_havok_deactivation_settings const *description);
};

#endif
