// The contact manager stores point positions and normals separately from their properties.
// This view covers the ID map and the storage fields used to access those arrays.

#ifndef HAVOK_CONTACT_STORAGE_H
#define HAVOK_CONTACT_STORAGE_H
#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_simple_contact_manager.h"

struct s_havok_stored_contact_point { __m128 position, normal; };
struct s_havok_contact_properties { unsigned char bytes[0x1c]; };
struct s_havok_contact_id_map
{
	unsigned char *data;
	long size, capacity_and_flags;
	void collect(s_havok_growable_array *out) const;
};
struct s_havok_contact_storage_view
{
	unsigned char unknown0[8];
	s_havok_contact_event_world *world;
	long remaining;
	unsigned char unknown10[0x20];
	s_havok_contact_id_map ids;
	unsigned long unknown3c[2];
	s_havok_stored_contact_point *points;
	unsigned char unknown48[0x58];
	s_havok_contact_properties *properties;
};
#endif
