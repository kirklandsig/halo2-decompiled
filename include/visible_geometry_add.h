/* Builds the renderer's list of visible geometry in g_material_records_storage.visible_geometry_entries. */

#ifndef VISIBLE_GEOMETRY_ADD_H
#define VISIBLE_GEOMETRY_ADD_H

#include "base_definitions.h"

union point3f;

/* Returns the entry index or NONE if geometry is NONE, section data is unavailable or all 850 slots are
   full. */
short __fastcall visible_geometry_add(
	long geometry, dword flags, long tag, dword key, long category, short instance, long material,
	byte *object, short mask, byte mode, void *context, long object_index, real intensity, long group,
	long group_type, bool outside, bool whole, bool first_component, real first_opacity,
	real second_opacity, real depth, word level, point3f const *position, real radius);

#endif
