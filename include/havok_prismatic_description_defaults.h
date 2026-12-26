/* A sliding joint starts without friction or a practical limit on travel. */

#ifndef HAVOK_PRISMATIC_DESCRIPTION_DEFAULTS_H
#define HAVOK_PRISMATIC_DESCRIPTION_DEFAULTS_H

/* Construct in the supplied storage with zero pivots and axes, identity relative rotation and travel
   from -FLT_MAX to FLT_MAX. For a valid joint, set axis_b and perpendicular_b to perpendicular unit vectors. */
void __cdecl havok_prismatic_description_initialize(void *storage);

#endif
