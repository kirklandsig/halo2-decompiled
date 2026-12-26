/* Finds the face of an icosahedron that a unit vector points through. */

#ifndef ICOSAHEDRON_FACES_H
#define ICOSAHEDRON_FACES_H

#include "base_definitions.h"

union vector3f;

enum { k_direction_face_count = 20 };

/* Returns the face index and stores the cosine of the angle to its normal. On an edge or corner, the first
   face in the octant's list wins a tie. */
long __fastcall icosahedron_nearest_face(vector3f const *direction, real *cosine);

#endif
