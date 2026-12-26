/* A rigid body keeps its collision shape and a motion that supplies its pose, velocity and mass. */

#ifndef HAVOK_BODY_MOTION_ENTITY_H
#define HAVOK_BODY_MOTION_ENTITY_H

#include "layout_checks.h"

#ifdef HAVOK_RIGID_BODY_ALLOCATION_VIEW
struct s_havok_body_description;
#else
#include "havok_tagged_objects.h"
#include "havok_world_object_descriptions.h"
#include "havok_entity_lifetime_events.h"

class c_havok_body_motion;
class c_havok_body_motion_type;
#endif

/* The body owns its current motion. A fixed or keyframed motion can retain the dynamic one it replaced.
   The allocation views use the same constructor name for the linker. */
class c_havok_rigid_body :
#ifdef HAVOK_RIGID_BODY_ALLOCATION_VIEW
	public HAVOK_RIGID_BODY_ALLOCATION_VIEW
#else
	public c_havok_physics_entity
#endif
{
public:
	c_havok_rigid_body(s_havok_body_description const *description);
#ifndef HAVOK_RIGID_BODY_ALLOCATION_VIEW
	virtual ~c_havok_rigid_body();
	virtual void *get_type_descriptor();

	unsigned short size_and_flags;
	unsigned short reference_count;
	void *world;  /* Null while detached. */
	void *collision_shape;
	long key;  /* NONE for the root shape. */
	/* Collision queries use the placement inside the current motion. */
	char *placement;
	long parent;
	long sweep_box_index;
	long object_id;
	unsigned char broadphase_type;
	char unknown25[3];
	long collision_filter;
	void *owner;
	s_havok_description_property_array pairs;
	union
	{
		c_havok_body_motion *motion;
		c_havok_body_motion_type *active_motion_object;
	};
	/* Motion changes set this for fixed bodies. */
	bool is_immovable;
	char unknown41[3];
	/* Null outside a simulation island. */
	void *group;
	unsigned char material_kind;
	char unknown49[3];
	/* Friction and restitution hold the bit patterns of floating-point coefficients. */
	long friction;
	long restitution;
	c_havok_referenced_object *deactivator;
	long island_index;
	short contact_report_delay;
	char unknown5e[2];
	/* The entity constructor and destructor in havok_entity_lifetime.cpp manage these lists. */
	s_havok_growable_array contact_listeners;
	long inline_contact_listener;
	s_havok_growable_array activation_listeners;
	s_havok_entity_listener_array entity_listeners;
	s_havok_entity_attachment_array constraints;
	s_havok_entity_attachment_array actions;

	/* Requests activation if the body belongs to an inactive island. */
	void havok_body_activate_if_inactive();
#endif
};
#ifndef HAVOK_RIGID_BODY_ALLOCATION_VIEW
CHECK_OFFSET(c_havok_rigid_body, pairs, 0x30);
CHECK_OFFSET(c_havok_rigid_body, motion, 0x3c);
CHECK_OFFSET(c_havok_rigid_body, material_kind, 0x48);
CHECK_OFFSET(c_havok_rigid_body, contact_report_delay, 0x5c);
CHECK_OFFSET(c_havok_rigid_body, entity_listeners, 0x7c);
#endif
CHECK_SIZE(c_havok_rigid_body, 0xa0);

class c_havok_shape_bounds_source;
struct s_havok_motion_sphere;

/* The sweep radius encloses the shape about the body's centre of mass. */
class c_havok_motion_radius_calculator
{
public:
	char unknown0[0xc];
	c_havok_shape_bounds_source *shape;
	char unknown10[0x2c];
	s_havok_motion_sphere *bound;

	void havok_motion_compute_bounding_radius();
};
CHECK_OFFSET(c_havok_motion_radius_calculator, shape, 0xc);
CHECK_OFFSET(c_havok_motion_radius_calculator, bound, 0x3c);

#endif
