/* Takes the bodies, joints and query volumes of an object's physics component out of the physics world. */

#ifndef HAVOK_COMPONENT_REMOVAL_H
#define HAVOK_COMPONENT_REMOVAL_H

struct s_havok_component;

/* Takes the component's joints, bodies and query volumes out of the physics world and detaches the
   listeners. The bodies remain in the component.
   A phantom is a volume that tracks the objects overlapping it and can push them. The objects in the
   component's phantoms wake up, and the list of overlaps is emptied. A phantom that carries bipeds also
   clears this object's carrier link on walking bipeds it carries.
   Components that track contacts discard their impacts and contacts. */
void __fastcall havok_component_remove_from_world(s_havok_component *component);

#endif
