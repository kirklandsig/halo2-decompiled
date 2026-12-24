// @flags /O2 /GL- /GX
// A physics entity owns its collidable and keeps lists of observers, constraints and actions.
// These routines set up the entity and notify listeners before releasing its references.
#include "havok_shape_owner.h"
#include "havok_entity_registry.h"
#include "havok_bsp_surface_keys.h"
#include "havok_entity_lifetime_events.h"

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_entity_owned_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

struct s_havok_body_description : s_havok_entity_description
{
	s_havok_body_description();
};

// The high bit of the capacity tells the destructor to leave the storage alone.
struct s_havok_entity_pointer_array
{
	long *data;
	long size;
	long capacity_and_flags;

	s_havok_entity_pointer_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_entity_pointer_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			long *block = data;
			g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(long), 0x12);
		}
	}
};

// The first observer fits inside the entity, so a single observer needs no separate allocation.
struct s_havok_inline_entity_observers
{
	long *data;
	long size;
	long capacity_and_flags;
	long storage[1];

	s_havok_inline_entity_observers()
	{
		capacity_and_flags = 0x80000001;
		data = storage;
		size = 0;
	}
	~s_havok_inline_entity_observers()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			long *block = data;
			g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(long), 0x12);
		}
	}
};

struct s_havok_entity_material
{
	unsigned char kind;
	float friction;
	float restitution;

	s_havok_entity_material() : friction(0.5f), restitution(0.4f) {}
};

class c_havok_physics_entity : public c_havok_world_shape_owner
{
public:
	REFERENCED_NEW_2D88A0(0x28)

	c_havok_physics_entity(s_havok_body_description const *description);
	virtual ~c_havok_physics_entity();
	ENTITY_REGISTRY_30BEB0

	long field_3c;
	unsigned char is_immovable;
	long owner_island;
	s_havok_entity_material material;
	c_havok_referenced_object *deactivator;
	long island_index;
	short contact_report_delay;
	s_havok_inline_entity_observers field_60;
	s_havok_entity_pointer_array field_70;
	s_havok_entity_pointer_array listeners;
	s_havok_entity_pointer_array field_88;
	s_havok_entity_pointer_array field_94;
};

// The new entity starts outside any island. The description supplies the material kind and the contact
// report delay in ticks. Friction and restitution keep their defaults.
// @retail 0x30beb0
c_havok_physics_entity::c_havok_physics_entity(s_havok_body_description const *description)
	: c_havok_world_shape_owner(description)
{
	collidable.owner = this;
	material.kind = description->material_kind;
	owner_island = 0;
	is_immovable = 0;
	contact_report_delay = description->contact_delay_ticks;
	deactivator = 0;
	island_index = -1;
}

// Listeners receive the destruction event while the deactivator is still available.
// A cached deactivator keeps one reference even after the entity releases its last one.
// @retail 0x30bf50
c_havok_physics_entity::~c_havok_physics_entity()
{
	havok_entity_notify_destroyed((c_havok_entity_listener_view *)this);
	c_havok_referenced_object *object = deactivator;
	if (object)
	{
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (havok_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				// The original calls the deleting destructor without another null check.
				((c_havok_entity_owned_reference *)object)->destroy(1);
			}
		}
	}
}

// The shape owner and the registry object store size and reference count at the same offsets,
// so both registry methods can use the shared implementation.
unsigned int c_havok_physics_entity::v1(char *buffer, unsigned int size)
{
	return ((c_a *)this)->c_a::v1(buffer, size);
}

void c_havok_physics_entity::v2(char const *name)
{
	((c_a *)this)->c_a::v2(name);
}
