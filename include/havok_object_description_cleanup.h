/* Physics object descriptions can own an array of body properties. */

#ifndef HAVOK_OBJECT_DESCRIPTION_CLEANUP_H
#define HAVOK_OBJECT_DESCRIPTION_CLEANUP_H

struct s_havok_body_property_storage
{
	unsigned char field_0[0xc];
	void *properties;
	long property_count;
	unsigned long property_capacity_and_flags;

	void havok_body_properties_release();
};

/* Free owned property storage. The array pointer, count and capacity stay unchanged. */
void __cdecl havok_description_release_properties(s_havok_body_property_storage *description);

#endif
