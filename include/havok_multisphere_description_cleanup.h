/* Releases the sphere array of a sphere set description, the record from which a multisphere shape is created.
   The array goes back to the allocator only if the high bit of its capacity is clear. A set bit marks storage
   that the description does not own. Pass the whole description to the release callback. */

#ifndef HAVOK_MULTISPHERE_DESCRIPTION_CLEANUP_H
#define HAVOK_MULTISPHERE_DESCRIPTION_CLEANUP_H

/* A view of s_havok_multisphere_description for the release callback. The callback needs only the pointer and
   capacity of its vectors. */
class c_havok_multisphere_array_owner
{
public:
	long user_value;
	void *data;
	long size;
	unsigned long capacity_and_flags;

	void release();
};

void __cdecl havok_multisphere_type_release_description(c_havok_multisphere_array_owner *description);

#endif
