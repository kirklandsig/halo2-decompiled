/* The world's default collision filter accepts all body pairs and ray hits. Four query interfaces follow
   its reference count so callers can test whole objects and individual shapes in a collection.
   Each test writes its answer to result. Every long argument except child_key is an address. */

#ifndef PHYSLIB_DEFAULT_FILTER_H
#define PHYSLIB_DEFAULT_FILTER_H

#include "physlib_referenced_objects.h"
#include "physlib_virtual_methods.h"

#define k_physlib_filter_tag 0x22

class c_physlib_default_collision_filter;

/* The reference-counted start of the filter. The world holds a reference to its current filter.
   Bit zero of flags requests storage release on destruction. PHYSLIB_FILTER_METHODS declares the name and type
   methods in the PC version. In the matching build it is empty. */
class c_physlib_filter_reference_base
{
public:
	c_physlib_filter_reference_base() : reference_count(1) {}
	virtual c_physlib_default_collision_filter *physlib_default_filter_destroy(unsigned int flags) = 0;
	PHYSLIB_FILTER_METHODS
	unsigned short size_and_flags; /* Allocation size in bytes. The high bit says that the object has a name. */
	unsigned short reference_count;
};

/* The world uses this interface to test a pair of whole bodies. */
class c_physlib_object_collision_filter
{
public:
	virtual void accept_body_pair(bool *result, long first_body, long second_body) = 0;
};

/* Tests a body against the collection child identified by child_key. query points to the collision input.
   This interface and the ray child interface each have a deleting destructor. The base implementations
   destroy only their own interfaces. The default filter overrides both to destroy the whole filter. */
class c_physlib_collection_collision_filter
{
public:
	virtual void accept_collection_collision(
		bool *result, long query, long body, long collection_body, long collection, long child_key) = 0;
	virtual c_physlib_default_collision_filter *physlib_default_filter_destroy(unsigned int flags);
};

/* Tests a ray against one child of a collection, so the filter can reject individual children by key. */
class c_physlib_ray_child_filter
{
public:
	virtual void accept_collection_ray(bool *result, long ray, long collection, long child_key) = 0;
	virtual c_physlib_default_collision_filter *physlib_default_filter_destroy(unsigned int flags);
};

/* The ray query uses this filter for a whole body. */
class c_physlib_ray_object_filter
{
public:
	virtual void accept_ray(bool *result, long ray, long body) = 0;
};

/* The world creates this filter when given a null replacement. All four tests write true to result. */
class c_physlib_default_collision_filter : public c_physlib_filter_reference_base,
	public c_physlib_object_collision_filter,
	public c_physlib_collection_collision_filter, public c_physlib_ray_child_filter, public c_physlib_ray_object_filter
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_filter_tag)
	c_physlib_default_collision_filter();

	/* Destroy the bases and return the original address, even if bit zero of flags released the storage. */
	virtual c_physlib_default_collision_filter *physlib_default_filter_destroy(unsigned int flags);

	virtual void accept_body_pair(bool *result, long first_body, long second_body);
	virtual void accept_collection_collision(
		bool *result, long query, long body, long collection_body, long collection, long child_key);
	virtual void accept_collection_ray(bool *result, long ray, long collection, long child_key);
	virtual void accept_ray(bool *result, long ray, long body);
};

#endif
