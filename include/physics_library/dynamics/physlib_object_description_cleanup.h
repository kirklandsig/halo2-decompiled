/* Physics object descriptions can own an array of body properties. */

#ifndef PHYSLIB_OBJECT_DESCRIPTION_CLEANUP_H
#define PHYSLIB_OBJECT_DESCRIPTION_CLEANUP_H

/* View of s_physlib_world_object_description. The first 12 bytes hold its collision filter, shape and
   broad phase type. */
struct s_physlib_body_property_storage
{
	unsigned char collision_settings[0xc];
	void *properties;
	long property_count;
	unsigned long property_capacity_and_flags;

	void physlib_body_properties_release();
};

/* Free owned property storage. The array pointer, count and capacity stay unchanged. */
void __cdecl physlib_description_release_properties(s_physlib_body_property_storage *description);

#endif
