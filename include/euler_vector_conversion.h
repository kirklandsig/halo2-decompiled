/* Turns rotations given as angles into the forward and up vectors of the same orientation. */

#ifndef EULER_VECTOR_CONVERSION_H
#define EULER_VECTOR_CONVERSION_H

union vector3f;
union vector2f;

/* Turns yaw, pitch and roll, the components i, j and k in radians, into forward and up vectors. */
void __fastcall angles_get_forward_and_up(vector3f const *rotation, vector3f *forward, vector3f *up);

/* Turns yaw and pitch, the components i and j in radians, into forward and up vectors with zero roll. */
void __fastcall yaw_pitch_get_forward_and_up(vector3f *forward, vector3f *up, vector2f const *rotation);

#endif
