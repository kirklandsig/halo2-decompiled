#ifndef CONTACT_STORAGE_318F10_H
#define CONTACT_STORAGE_318F10_H
#include <xmmintrin.h>
#include "growable_array_2d91d0.h"
#include "havok_simple_contact_manager.h"

// Accessed storage prefix only; this does not reconstruct the virtual interface.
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
