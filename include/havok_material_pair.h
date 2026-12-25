/* Havok uses the materials on both sides of a contact to set friction and restitution. */

#ifndef HAVOK_MATERIAL_PAIR_H
#define HAVOK_MATERIAL_PAIR_H

#include "base_definitions.h"

struct s_havok_material_body;

/* Each coefficient defaults to the geometric mean of the two material values. */
void __fastcall havok_combine_contact_materials(
	real *friction, real *restitution, short *own_id, short *other_id, s_havok_material_body *own_body,
	s_havok_material_body *other_body, long component_index, long other_index);

#endif
