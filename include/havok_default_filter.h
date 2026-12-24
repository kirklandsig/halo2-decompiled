// The world's default collision filter accepts all body pairs and ray hits. Four query interfaces follow
// its reference count so callers can test whole objects and individual shapes in a collection.
#ifndef HAVOK_DEFAULT_FILTER_H
#define HAVOK_DEFAULT_FILTER_H

#include "havok_referenced_objects.h"

class c_havok_default_collision_filter;

class c_havok_filter_reference_base
{
public:
	c_havok_filter_reference_base() : reference_count(1) {}
	virtual c_havok_default_collision_filter *havok_default_filter_destroy(unsigned int flags) = 0;
#if GAME_BUILD
	/* The PC game calls the four shared reference object methods through the table at 0x4138dc. */
	virtual unsigned int v1(char *buffer, unsigned int size);
	virtual void v2(char const *name);
	virtual void *v3();
	virtual void v4(dword) {}
#endif
	unsigned short memory_size;
	unsigned short reference_count;
};

class c_havok_object_collision_filter
{
public:
	virtual void havok_default_accept_body_pair(bool *, long, long) = 0;
};

class c_havok_collection_collision_filter
{
public:
	virtual void havok_default_accept_collection_collision(bool *, long, long, long, long, long) = 0;
	virtual c_havok_default_collision_filter *havok_default_filter_destroy(unsigned int flags);
};

class c_havok_ray_child_filter
{
public:
	virtual void havok_default_accept_collection_ray(bool *, long, long, long) = 0;
	virtual c_havok_default_collision_filter *havok_default_filter_destroy(unsigned int flags);
};

class c_havok_ray_object_filter
{
public:
	virtual void accept_ray(bool *, long, long) = 0;
};

class c_havok_default_collision_filter : public c_havok_filter_reference_base, public c_havok_object_collision_filter,
	public c_havok_collection_collision_filter, public c_havok_ray_child_filter, public c_havok_ray_object_filter
{
public:
	REFERENCED_NEW_2D88A0(0x22)
	c_havok_default_collision_filter();
	virtual c_havok_default_collision_filter *havok_default_filter_destroy(unsigned int flags);
	virtual void havok_default_accept_body_pair(bool *, long, long);
	virtual void havok_default_accept_collection_collision(bool *, long, long, long, long, long);
	virtual void havok_default_accept_collection_ray(bool *, long, long, long);
	virtual void accept_ray(bool *, long, long);
};

#endif
