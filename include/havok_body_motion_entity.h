/* A rigid body keeps its collision shape and a motion that supplies its pose, velocity and mass.
   A second view computes the radius of a sphere around the center of mass that encloses the shape. */

#ifndef HAVOK_BODY_MOTION_ENTITY_H
#define HAVOK_BODY_MOTION_ENTITY_H

#include "layout_checks.h"
#include "havok_physics_entity.h"
#include "havok_world_object_descriptions.h"
#include "havok_entity_lifetime_events.h"

class c_havok_body_motion;
class c_havok_body_motion_type;

/* The body owns its current motion. A fixed or keyframed motion can retain the dynamic one it replaced.
   c_havok_entity_configuration in havok_world_object_descriptions.h shows the same fields up to
   contact_report_delay. That header explains the parent, the broad phase types, the response types
   and the unit of the delay. */
class c_havok_rigid_body : public c_havok_physics_entity
{
public:
	c_havok_rigid_body(s_havok_body_description const *description);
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
	s_havok_description_property_array properties;  /* Settings looked up by key, as in s_havok_entity_property. */
	union
	{
		c_havok_body_motion *motion;
		c_havok_body_motion_type *active_motion_object;
	};
	/* True for a fixed body. The constructor and every motion change set it. */
	bool is_immovable;
	char unknown41[3];
	/* The island groups the bodies that sleep and wake together. Null outside an island. */
	void *simulation_island;
	unsigned char response_type;
	char unknown49[3];
	/* Friction and restitution hold the bit patterns of floating-point coefficients. */
	long friction;
	long restitution;
	c_havok_referenced_object *deactivator;
	long island_index;  /* Position of this body in the island's body list. */
	short contact_report_delay;
	char unknown5e[2];
	/* The entity constructor and destructor in havok_entity_lifetime.cpp manage these lists.
	   contact_listeners starts with room for one listener in inline_contact_listener. */
	s_havok_growable_array contact_listeners;
	long inline_contact_listener;
	s_havok_growable_array activation_listeners;
	s_havok_entity_listener_array entity_listeners;
	s_havok_entity_attachment_array constraints;
	s_havok_entity_attachment_array actions;

	/* Requests activation if the body belongs to an inactive island. */
	void havok_body_activate_if_inactive();
};
CHECK_OFFSET(c_havok_rigid_body, properties, 0x30);
CHECK_OFFSET(c_havok_rigid_body, motion, 0x3c);
CHECK_OFFSET(c_havok_rigid_body, simulation_island, 0x44);
CHECK_OFFSET(c_havok_rigid_body, response_type, 0x48);
CHECK_OFFSET(c_havok_rigid_body, contact_report_delay, 0x5c);
CHECK_OFFSET(c_havok_rigid_body, entity_listeners, 0x7c);
CHECK_SIZE(c_havok_rigid_body, 0xa0);

class c_havok_shape_bounds_source;
struct s_havok_motion_sphere;

/* A view of a rigid body with only its shape and its motion. havok_motion_compute_bounding_radius sets the
   motion's sweep radius: the radius of a sphere around the center of mass that encloses the shape. The motion
   uses it to estimate travel due to rotation. */
class c_havok_motion_radius_calculator
{
public:
	char body_before_shape[0xc];
	c_havok_shape_bounds_source *shape;
	char body_before_motion[0x2c];
	s_havok_motion_sphere *motion;

	void havok_motion_compute_bounding_radius();
};
CHECK_OFFSET(c_havok_motion_radius_calculator, shape, 0xc);
CHECK_OFFSET(c_havok_motion_radius_calculator, motion, 0x3c);

#endif
