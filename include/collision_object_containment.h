/* Tells whether a point lies inside the collision model of an object, in the pose and with the
   permutations that the object has at the moment. */

#ifndef COLLISION_OBJECT_CONTAINMENT_H
#define COLLISION_OBJECT_CONTAINMENT_H

struct s_collision_model_lookup;
union point3f;

/* Returns true if the world point lies inside the object's collision model. A point is in solid
   space if any selected BSP has no leaf at the point in its node's coordinates.
   The caller must first initialize lookup successfully with s_collision_model_lookup::initialize.
   For a node of zero scale the test uses the local origin. */
bool __fastcall collision_model_is_point_inside(s_collision_model_lookup *lookup, const point3f *point);

#endif
