// @flags /O2 /GL- /GX
// The start and the end of a physics entity, and its registered name. The constructor and the destructor of
// c_physlib_entity stand below the arrays that an entity is made of. The destructor notifies listeners,
// constraints and actions before it releases the deactivator, the object that decides when the entity can sleep.
#include "physlib_shape_owner.h"
#include "physlib_motion_description.h"
#include "physlib_entity_registry.h"
#include "physlib_object_base.h"
#include "physlib_entity_lifetime_events.h"
#include "physlib_reference.h"

#define k_physlib_inline_contact_listener_count 1

// The deactivator's virtual table starts with its deleting destructor.
class c_physlib_entity_owned_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// A list of listeners, constraints or actions that starts empty.
// The high bit of the capacity tells the destructor to leave the storage alone.
struct s_physlib_entity_pointer_array
{
	long *data;
	long size;
	long capacity_and_flags;

	s_physlib_entity_pointer_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_entity_pointer_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			long *block = data;
			g_physlib_block_allocator->release_block(block,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(long), k_physlib_array_block_tag);
		}
	}
};

// The list of the objects that hear of the entity's contacts.
// The first listener fits inside the entity, so a single one needs no separate allocation.
struct s_physlib_inline_contact_listeners
{
	long *data;
	long size;
	long capacity_and_flags;
	long storage[k_physlib_inline_contact_listener_count];

	s_physlib_inline_contact_listeners()
	{
		capacity_and_flags = k_physlib_array_unowned_flag | k_physlib_inline_contact_listener_count;
		data = storage;
		size = 0;
	}
	~s_physlib_inline_contact_listeners()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			long *block = data;
			g_physlib_block_allocator->release_block(block,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(long), k_physlib_array_block_tag);
		}
	}
};

// How the entity behaves in a contact.
struct s_physlib_entity_material
{
	unsigned char response_type; // One of the contact responses in physlib_contact_response.h.
	float friction;
	float restitution;

	s_physlib_entity_material() : friction(0.5f), restitution(0.4f) {}
};

// The rigid body view in physlib_body_motion_entity.h leaves list construction and cleanup to this base.
// The deleting destructor uses the shorter allocation view in physlib_entity.h.
// This view of c_physlib_entity constructs the shape owner and listener arrays to match the original's code.
#define c_physlib_entity_base_view c_physlib_entity
class c_physlib_entity_base_view : public c_physlib_world_shape_owner
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_entity_allocation_tag)

	c_physlib_entity_base_view(s_physlib_body_description const *description);
	virtual ~c_physlib_entity_base_view();
	PHYSLIB_ENTITY_REGISTRY

	long motion;
	unsigned char is_immovable;
	long owner_island;
	s_physlib_entity_material material;
	c_physlib_referenced_object *deactivator;
	long island_index;
	short contact_report_delay;
	s_physlib_inline_contact_listeners contact_listeners;
	s_physlib_entity_pointer_array activation_listeners;
	s_physlib_entity_pointer_array entity_listeners;
	s_physlib_entity_pointer_array constraints;
	s_physlib_entity_pointer_array actions;
};
#undef c_physlib_entity_base_view

// Sets up an entity from its description. It starts outside any simulation island, a group of bodies solved together.
// The description supplies the response type, which says how the body responds to contacts, and the number of contact
// processing calls to skip between reports. Friction and restitution keep their defaults.
// @retail 0x30beb0
c_physlib_entity::c_physlib_entity(s_physlib_body_description const *description)
	: c_physlib_world_shape_owner(description)
{
	collidable.owner = this;
	material.response_type = description->response_type;
	owner_island = 0;
	is_immovable = 0;
	contact_report_delay = description->contact_report_delay;
	deactivator = 0;
	island_index = NONE;
}

// Notifies the entity's lifetime listeners, constraints and actions of its destruction,
// then releases its deactivator. The deactivator remains available during the callbacks.
// A deactivator stored in the loaded map's tag data keeps one reference even after the entity releases its last one.
// @retail 0x30bf50
c_physlib_entity::~c_physlib_entity()
{
	physlib_entity_notify_destroyed((c_physlib_entity_listener_view *)this);
	c_physlib_referenced_object *object = deactivator;
	if (object)
	{
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (physlib_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				// The original calls the deleting destructor without another null check.
				((c_physlib_entity_owned_reference *)object)->destroy(k_physlib_destroy_free_storage_flag);
			}
		}
	}
}

// Copies up to size bytes of the entity's registered name and returns its full length.
// Bit 15 of the entity's flags tells whether it has a name in the registry.
// An unnamed entity returns zero and leaves the buffer untouched.
// A name of size bytes or more leaves no terminator.
unsigned int c_physlib_entity::copy_name(char *buffer, unsigned int size)
{
	return ((c_physlib_object_base *)this)->c_physlib_object_base::copy_name(buffer, size);
}

// Registers a name for the entity, or removes the entry if name is null.
// Updates bit 15 of the entity's flags to track whether it has a name in the registry.
void c_physlib_entity::set_name(char const *name)
{
	((c_physlib_object_base *)this)->c_physlib_object_base::set_name(name);
}
