/* Physics object descriptions can own an array of body properties. */

#ifndef HAVOK_OBJECT_DESCRIPTION_CLEANUP_H
#define HAVOK_OBJECT_DESCRIPTION_CLEANUP_H

/* View of s_havok_world_object_description. The first 12 bytes hold its collision filter, shape and
   broad phase type. */
struct s_havok_body_property_storage
{
	unsigned char collision_settings[0xc];
	void *properties;
	long property_count;
	unsigned long property_capacity_and_flags;

	void havok_body_properties_release();
};

/* Free owned property storage. The array pointer, count and capacity stay unchanged. */
void __cdecl havok_description_release_properties(s_havok_body_property_storage *description);

#endif
