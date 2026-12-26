/* Pass the whole sphere set description. Release its sphere storage only if the capacity's high bit is clear. */

#ifndef HAVOK_MULTISPHERE_DESCRIPTION_CLEANUP_H
#define HAVOK_MULTISPHERE_DESCRIPTION_CLEANUP_H

/* The release callback needs the pointer and capacity of s_havok_multisphere_description.vectors. */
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
