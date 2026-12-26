/* Builds the collision shape of a vehicle's friction points from sets of up to eight spheres. */

#ifndef VEHICLE_SPHERE_SHAPES_H
#define VEHICLE_SPHERE_SHAPES_H

/* At map load, builds the first geometry entry's list in place and numbers its sphere sets from one.
   Does nothing if the physics definition has no geometry or the list has no sets. */
void __fastcall vehicle_construct_sphere_shapes(void *vehicle_physics);

#endif
