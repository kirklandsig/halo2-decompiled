/* The physics library uses the materials on both sides of a contact to set friction and restitution. */

#ifndef PHYSLIB_MATERIAL_PAIR_H
#define PHYSLIB_MATERIAL_PAIR_H

#include "base_definitions.h"

struct s_physlib_material_body;

/* Write both material IDs and the geometric mean of each pair of coefficients. When neither component
   index is NONE and a vehicle hits a biped at a vehicle root speed above one world unit per second,
   set friction to zero and restitution to one. */
void __fastcall physlib_combine_contact_materials(
	real *friction, real *restitution, short *own_material_index, short *other_material_index,
	s_physlib_material_body *own_body, s_physlib_material_body *other_body,
	long component_index, long other_component_index);

#endif
