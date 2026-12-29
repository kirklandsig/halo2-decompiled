/* Builds the collision shape of a vehicle's friction points from sets of up to eight spheres. */

#ifndef VEHICLE_SPHERE_SHAPES_H
#define VEHICLE_SPHERE_SHAPES_H

/* Builds the shape that finds ground contacts for the vehicle's friction points.
   Map loading builds it in the memory of the tag's first geometry entry.
   vehicle_physics points to the tag's s_vehicle_physics_definition.
   The shape is a list that numbers its sphere sets from one.
   When a sphere hits a shape whose user data is a number from 1 through 16, each preceding sphere set adds
   eight to the sphere index to give the friction point index. Otherwise the sphere index stands alone.
   Does nothing if the physics definition has no geometry or the list has no sets. */
void __fastcall vehicle_construct_sphere_shapes(void *vehicle_physics);

#endif
