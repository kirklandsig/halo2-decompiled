/* Releases the sphere array of a sphere set description, the record from which a multisphere shape is created.
   The array goes back to the allocator only if the high bit of its capacity is clear. A set bit marks storage
   that the description does not own. Pass the whole description to the release callback. */

#ifndef PHYSLIB_MULTISPHERE_DESCRIPTION_CLEANUP_H
#define PHYSLIB_MULTISPHERE_DESCRIPTION_CLEANUP_H

/* A view of s_physlib_multisphere_description for the release callback. The callback needs only the pointer and
   capacity of its vectors. */
class c_physlib_multisphere_array_owner
{
public:
	long user_value;
	void *data;
	long size;
	unsigned long capacity_and_flags;

	void release();
};

void __cdecl physlib_multisphere_type_release_description(c_physlib_multisphere_array_owner *description);

#endif
