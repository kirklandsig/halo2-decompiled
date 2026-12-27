/* The world's default collision filter accepts all body pairs and ray hits. Four query interfaces follow
   its reference count so callers can test whole objects and individual shapes in a collection. */

#ifndef HAVOK_DEFAULT_FILTER_H
#define HAVOK_DEFAULT_FILTER_H

#include "havok_referenced_objects.h"

#define k_havok_filter_tag 0x22

class c_havok_default_collision_filter;

/* The world holds a reference to its current filter. Bit zero of flags requests storage release on destruction. */
class c_havok_filter_reference_base
{
public:
	c_havok_filter_reference_base() : reference_count(1) {}
	virtual c_havok_default_collision_filter *havok_default_filter_destroy(unsigned int flags) = 0;
#if GAME_BUILD
	/* Copy the filter's name from the shared PC object name registry and return its full length.
	   A name of size bytes or more leaves no terminator. No name leaves the buffer untouched and returns zero. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor();
	virtual void add_referenced_object(dword object) {}
#endif
	unsigned short size_and_flags; /* Allocation size in bytes. The PC name registry uses the high bit. */
	unsigned short reference_count;
};

/* The world uses this interface to test a pair of whole bodies. */
class c_havok_object_collision_filter
{
public:
	virtual void accept_body_pair(bool *result, long first_body, long second_body) = 0;
};

/* A collection supplies the key of the child being tested against the other body. */
class c_havok_collection_collision_filter
{
public:
	virtual void accept_collection_collision(
		bool *result, long query, long body, long collection_body, long collection, long child_key) = 0;
	virtual c_havok_default_collision_filter *havok_default_filter_destroy(unsigned int flags);
};

/* A ray through a collection can reject individual children by key. */
class c_havok_ray_child_filter
{
public:
	virtual void accept_collection_ray(bool *result, long ray, long collection, long child_key) = 0;
	virtual c_havok_default_collision_filter *havok_default_filter_destroy(unsigned int flags);
};

/* The ray query uses this filter for a whole body. */
class c_havok_ray_object_filter
{
public:
	virtual void accept_ray(bool *result, long ray, long body) = 0;
};

/* The world creates this filter when given a null replacement. All four tests write true to result. */
class c_havok_default_collision_filter : public c_havok_filter_reference_base, public c_havok_object_collision_filter,
	public c_havok_collection_collision_filter, public c_havok_ray_child_filter, public c_havok_ray_object_filter
{
public:
	HAVOK_REFERENCED_NEW(k_havok_filter_tag)
	c_havok_default_collision_filter();

	/* Destroy the bases and return the original address, even if bit zero of flags released the storage. */
	virtual c_havok_default_collision_filter *havok_default_filter_destroy(unsigned int flags);

	virtual void accept_body_pair(bool *result, long first_body, long second_body);
	virtual void accept_collection_collision(
		bool *result, long query, long body, long collection_body, long collection, long child_key);
	virtual void accept_collection_ray(bool *result, long ray, long collection, long child_key);
	virtual void accept_ray(bool *result, long ray, long body);
};

#endif
