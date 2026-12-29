/* Chooses the axis to drop when projecting a plane onto two dimensions from its normal. */

#ifndef VECTOR_DOMINANT_AXIS_H
#define VECTOR_DOMINANT_AXIS_H

union vector3f;

/* Returns 0, 1 or 2 for the largest absolute component. Ties favor k over j over i. */
short __fastcall vector3f_get_dominant_axis(vector3f const *vector);

#endif
