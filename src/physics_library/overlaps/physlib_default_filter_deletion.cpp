// @flags /O2 /GL-
// The default collision filter releases its base objects and optionally returns its storage to the allocator.
// In the PC version, physlib_filter_methods.h at the end adds the filter's name and type methods.
#include "physlib_default_filter.h"
#include "pair_filter_class.h"
#include "physlib_collision_filter_destruction.h"

#define k_destroy_release_storage_flag 1

// Destroy just the collection interface base and return its original address.
// The function after this one does the same for the ray child interface. Bit zero of flags requests storage release.
c_physlib_default_collision_filter *c_physlib_collection_collision_filter::physlib_default_filter_destroy(unsigned int flags)
{
	pair_collection_filter *part = (pair_collection_filter *)this;
	part->pair_collection_filter::~pair_collection_filter();
	if (flags & k_destroy_release_storage_flag)
	{
		::operator delete(part);
	}
	return (c_physlib_default_collision_filter *)part;
}

c_physlib_default_collision_filter *c_physlib_ray_child_filter::physlib_default_filter_destroy(unsigned int flags)
{
	pair_ray_collection_filter *part = (pair_ray_collection_filter *)this;
	part->pair_ray_collection_filter::~pair_ray_collection_filter();
	if (flags & k_destroy_release_storage_flag)
	{
		::operator delete(part);
	}
	return (c_physlib_default_collision_filter *)part;
}

// Calls through the collection and ray child interfaces adjust the object pointer by 0xc and 0x10.
// @retail 0x30d230 adjustor c_physlib_default_collision_filter::physlib_default_filter_destroy 0xc
// @retail 0x30d240 adjustor c_physlib_default_collision_filter::physlib_default_filter_destroy 0x10

// Destroys the filter's base objects and returns the original filter address.
// With bit zero set, the allocator reclaims the storage before the function returns.
// @retail 0x30d250
c_physlib_default_collision_filter *c_physlib_default_collision_filter::physlib_default_filter_destroy(unsigned int flags)
{
	physlib_collision_filter_destroy_bases((c_physlib_collision_filter_bases *)this);
	if (flags & k_destroy_release_storage_flag)
	{
		g_physlib_block_allocator->release_block(this, size_and_flags, k_physlib_filter_tag);
	}
	return this;
}

#include "physlib_filter_methods.h"
