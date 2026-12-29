/* Looks up the c_particle_tag_interface (effects.h) through which the particle code reads a tag. */

#ifndef PARTICLE_TAG_INTERFACE_H
#define PARTICLE_TAG_INTERFACE_H

class c_particle_tag_interface;

/* Returns the interface for a particle or particle model tag, set to that tag, or null for a tag of
   another group. There is one interface object of each kind, so the next call for that kind changes it. */
c_particle_tag_interface *__fastcall particle_get_tag_interface(long tag_index);

#endif
