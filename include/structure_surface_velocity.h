#ifndef STRUCTURE_SURFACE_VELOCITY_H
#define STRUCTURE_SURFACE_VELOCITY_H

union vector3f;

/* The surface moves opposite the shader scroll along each material basis vector. */
bool __fastcall structure_get_surface_velocity(long index, vector3f *result);

#endif
