/* Tells whether a point lies inside the collision model of an object, in the pose and with the
   permutations that the object has at the moment. */

#ifndef COLLISION_OBJECT_CONTAINMENT_H
#define COLLISION_OBJECT_CONTAINMENT_H

struct s_collision_model_lookup;
union point3f;

/* Moves the point into the space of each BSP's node and looks for its leaf there; a point without a leaf
   is in solid space. */
bool __fastcall collision_model_is_point_inside(s_collision_model_lookup *lookup, const point3f *point);

#endif
