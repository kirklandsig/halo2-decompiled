// Physics entities return their blocks to the allocator using tag 0x28 and the size stored at byte offset 4.

#ifndef HAVOK_TAGGED_OBJECTS_H
#define HAVOK_TAGGED_OBJECTS_H
#include "havok_entity_registry.h"
#include "havok_referenced_objects.h"
#include "counted_reference_objects.h"
#include "havok_world_body_access.h"
#include "layout_checks.h"

struct s_havok_entity_allocation_header;

struct s_havok_body_description;

class c_havok_physics_entity
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x28, s_havok_entity_allocation_header, havok_entity_free_block)
	c_havok_physics_entity(s_havok_body_description const *description);
	virtual ~c_havok_physics_entity();
	HAVOK_ENTITY_REGISTRY
};

#endif
