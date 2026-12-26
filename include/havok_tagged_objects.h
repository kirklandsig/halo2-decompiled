/* A rigid body starts as a physics entity with a material, a contact delay and an optional name in the object
   registry. */

#ifndef HAVOK_TAGGED_OBJECTS_H
#define HAVOK_TAGGED_OBJECTS_H

#include "havok_entity_registry.h"
#include "havok_referenced_objects.h"
#include "counted_reference_objects.h"
#include "havok_world_body_access.h"
#include "layout_checks.h"

struct s_havok_body_description;

/* The rigid body supplies the fields after the vtable in havok_body_motion_entity.h.
   The deleting destructor uses havok_entity_free_block. The constructor and destructor in
   havok_entity_lifetime.cpp also need the base and the entity's member arrays. */
class c_havok_physics_entity
{
public:
	REFERENCED_NEW_WITH_RELEASE(k_havok_entity_allocation_tag, s_havok_entity_allocation_header,
		havok_entity_free_block)

	/* Initializes the entity with the material kind and contact report delay from description.
	   The delay counts calls to process contacts to skip between reports.
	   The entity starts outside any simulation island, a group of bodies simulated together. */
	c_havok_physics_entity(s_havok_body_description const *description);
	/* Notifies listeners that the entity is being destroyed before releasing the deactivator.
	   The deactivator decides when the entity can sleep. */
	virtual ~c_havok_physics_entity();
	HAVOK_ENTITY_REGISTRY
};

#endif
