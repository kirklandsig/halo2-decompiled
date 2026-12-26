/* A rigid body starts as a physics entity with a material, a contact delay and an optional name in the object
   registry. */

#ifndef HAVOK_TAGGED_OBJECTS_H
#define HAVOK_TAGGED_OBJECTS_H

#include "havok_entity_registry.h"
#include "havok_referenced_objects.h"
#include "counted_reference_objects.h"
#include "havok_world_body_access.h"
#include "layout_checks.h"

enum { k_havok_entity_allocation_tag = 0x28 };

struct s_havok_body_description;

/* The rigid body uses this view for allocation and the registry methods. */
class c_havok_physics_entity
{
public:
	REFERENCED_NEW_WITH_RELEASE(k_havok_entity_allocation_tag, s_havok_entity_allocation_header,
		havok_entity_free_block)

	/* Takes the material kind and contact delay in ticks from description. Starts outside any island. */
	c_havok_physics_entity(s_havok_body_description const *description);
	/* Notifies listeners before releasing the deactivator. */
	virtual ~c_havok_physics_entity();
	HAVOK_ENTITY_REGISTRY
};

#endif
