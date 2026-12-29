/* A deactivator decides when physics can stop advancing a resting body.
   The body can use a shared deactivator that keeps it awake or its own motion deactivator.
   The motion tests allow sleep when position and rotation stay close to a reference pose.
   The strict and relaxed tests keep separate poses and update them only on failure.
   An island is a group of bodies that sleep together. It sleeps after six rounds in which all its bodies
   pass the strict test, or after one such round of the relaxed test. A failed round leaves the strict
   count unchanged. By default the strict test has tighter limits. Its timer period is 0.2 seconds.
   The relaxed timer period is 10 seconds. Each test becomes due when its timer exceeds its period.
   If both are due, only the strict test runs on that step.
   Game objects can override either test to keep a body awake. */

#ifndef PHYSLIB_MOTION_DEACTIVATOR_H
#define PHYSLIB_MOTION_DEACTIVATOR_H

#include "physlib_contact_row_builder.h"
#include "physlib_named_reference.h"
#include "layout_checks.h"
#include "physlib_deactivator_description.h"

#define k_deactivator_radius_squared_unset -1.0f

enum { k_physlib_motion_deactivator_kind = 2 };

class c_physlib_entity_view;
class c_physlib_deactivation_shape;

/* Saved sleep settings hold distance limits in world units. The rotation test multiplies the squared
   quaternion difference by radius_squared and compares it with the square of its limit. */
struct s_physlib_deactivation_settings : s_physlib_shared_deactivator_description
{
	long radius_squared; /* Float bits. A value of -1.0f means the radius is unset. */
	real strict_distance_limit;
	real strict_rotation_distance_limit;
	real relaxed_distance_limit;
	real relaxed_rotation_distance_limit;
	s_physlib_deactivation_settings();
};

/* Each test returns its own vote on whether the body can sleep. */
struct s_physlib_sleep_test_result
{
	char can_sleep;
	s_physlib_sleep_test_result() {}
	s_physlib_sleep_test_result(bool allowed) : can_sleep(allowed) {}
};

/* The counted base handles name lookup and cleanup in the shared registry. */
typedef c_physlib_named_reference c_physlib_deactivator_base;

/* Return the block to the physics allocator using the size stored in its header. */
void __cdecl physlib_deactivator_free(void *block);

/* The entity keeps this motion history. The game adds object and rigid body indices in
   c_physlib_object_deactivator so an airborne walker or a vehicle with active controls can stay awake. */
class c_physlib_motion_deactivator : public c_physlib_deactivator_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_deactivator_tag)
	float radius_squared; /* One quarter of the squared bounds diagonal, or -1 if there is no shape. */
	byte unknown0c[4];
	__m128 strict_position;
	__m128 strict_rotation;
	__m128 relaxed_position;
	__m128 relaxed_rotation;
	float strict_distance_limit;
	float strict_rotation_distance_limit;
	float relaxed_distance_limit;
	float relaxed_rotation_distance_limit;

	/* Initialize the sleep limits, squared radius and reference poses.
	   The entity constructor uses the default limits and measures the shape.
	   The other restores the saved radius and limits. Both set the reference positions
	   to FLT_MAX so each test first saves the body's pose. */
	c_physlib_motion_deactivator(c_physlib_entity_view *entity);
	c_physlib_motion_deactivator(s_physlib_deactivation_settings const *description);
	virtual void *get_type_descriptor();

	/* Return true if the changes in the body origin and rotation are both strictly below their limits.
	   Each test compares against the last pose that failed that test.
	   A failure replaces that test's reference pose. */
	virtual s_physlib_sleep_test_result physlib_body_can_sleep_strict(void *body);
	virtual s_physlib_sleep_test_result physlib_body_can_sleep_relaxed(void *body);
	virtual long kind() { return k_physlib_motion_deactivator_kind; }

	/* Measure the local bounds and return the new squared radius, or -1 if the shape is null.
	   With -1 and a positive rotation distance limit, the rotation test always passes. */
	float update_radius_squared(c_physlib_deactivation_shape const *shape);

	/* Transfer the limits and radius without copying the reference poses. */
	void export_description(s_physlib_deactivation_settings *description) const;
	void import_description(s_physlib_deactivation_settings const *description);
};

/* The object's component identifies the body by rigid_body_index. */
class c_physlib_object_deactivator : public c_physlib_motion_deactivator
{
public:
	long object_index;
	long rigid_body_index;
	c_physlib_object_deactivator(c_physlib_entity_view *entity, long owner_object_index);
	virtual s_physlib_sleep_test_result physlib_body_can_sleep_strict(void *body);
	virtual s_physlib_sleep_test_result physlib_body_can_sleep_relaxed(void *body);
	static void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block,
			((c_physlib_object_deactivator *)block)->size_and_flags, k_physlib_deactivator_tag);
	}
};
CHECK_SIZE(c_physlib_object_deactivator, 0x70);

class c_physlib_reference_counted;
class c_physlib_deactivator_kind;

/* A rigid body seen as the holder of its deactivator. Collision listeners query the deactivator's kind. */
struct s_physlib_body_deactivator_slot
{
	byte body_prefix[0x54]; /* The body's fields before the deactivator. */
	union
	{
		c_physlib_reference_counted *deactivator;
		c_physlib_deactivator_kind *deactivator_for_kind_query;
	};

	/* Takes a reference to the replacement and releases the old deactivator. */
	void physlib_body_set_deactivator(c_physlib_reference_counted *new_deactivator);
};
CHECK_OFFSET(s_physlib_body_deactivator_slot, deactivator, 0x54);

/* A rigid body that chooses its deactivator. */
class c_physlib_entity_deactivator_view : public s_physlib_body_deactivator_slot
{
public:
	/* Selects the body's deactivator by kind. c_physlib_shared_deactivator::_physlib_deactivator_kind_shared gives the
	   shared one, which keeps the body awake, and k_physlib_motion_deactivator_kind a new one of the body's own.
	   A deactivator whose kind already matches stays. Any other kind changes nothing. */
	void select_deactivator(long deactivator_kind);
};

#endif
