/* The physics entity, the base class of a rigid body: an object in the physics world. It has a material, a delay
   between its contact reports and an optional name in the object registry. */

#ifndef HAVOK_PHYSICS_ENTITY_H
#define HAVOK_PHYSICS_ENTITY_H

#include "havok_entity_registry.h"
#include "havok_referenced_objects.h"
#include "counted_reference_objects.h"
#include "havok_world_body_access.h"
#include "layout_checks.h"

struct s_havok_body_description;

/* This declaration has no fields. c_havok_rigid_body in havok_body_motion_entity.h lists them behind the pointer to the
   virtual functions, and havok_entity_lifetime.cpp has a longer view of this class for the constructor and the
   destructor, with the arrays that they set up and release. */
class c_havok_physics_entity
{
public:
	HAVOK_REFERENCED_NEW(k_havok_entity_allocation_tag)

	/* Sets up the entity with the response type and the contact report delay from description. The delay is how many
	   times the contacts are processed without a report between two reports. Of two bodies in contact, the shorter
	   delay counts.
	   The entity starts outside any simulation island, a group of bodies simulated together. */
	c_havok_physics_entity(s_havok_body_description const *description);
	/* Tells the listeners, constraints and actions that the entity is being destroyed. Then releases the deactivator,
	   the object that decides when the entity can sleep. */
	virtual ~c_havok_physics_entity();
	HAVOK_ENTITY_REGISTRY
};

#endif
