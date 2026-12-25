/* Finds the axis along which a vector is longest. */

#ifndef VECTOR_DOMINANT_AXIS_H
#define VECTOR_DOMINANT_AXIS_H

union vector3f;

/* Returns the index (0 to 2) of the component with the largest absolute value. Of equal ones the last
   counts. */
short __fastcall vector3f_get_dominant_axis(vector3f const *v);

#endif
