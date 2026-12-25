/* Turns rotations given as angles into the forward and up vectors of the same orientation. */

#ifndef EULER_VECTOR_CONVERSION_H
#define EULER_VECTOR_CONVERSION_H

union vector3f;
union vector2f;

/* The components i, j and k give yaw, pitch and roll in radians. */
void __fastcall angles_get_forward_and_up(vector3f const *rotation, vector3f *forward, vector3f *up);

/* The same for a yaw (i) and a pitch (j), with the third angle 0. */
void __fastcall yaw_pitch_get_forward_and_up(vector3f *forward, vector3f *up, vector2f const *rotation);

#endif
