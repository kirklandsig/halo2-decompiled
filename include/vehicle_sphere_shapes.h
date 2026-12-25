/* Builds the collision shape of a vehicle's friction points in the memory of its definition: sets of up to
   eight spheres, joined in one list. */

#ifndef VEHICLE_SPHERE_SHAPES_H
#define VEHICLE_SPHERE_SHAPES_H

/* At map load, builds the list in place in the physics part of the vehicle definition. */
void __fastcall vehicle_construct_sphere_shapes(void *vehicle_physics);

#endif
