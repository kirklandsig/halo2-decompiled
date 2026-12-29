/* Takes the bodies, joints and query volumes of an object's physics component out of the physics world. */

#ifndef PHYSLIB_COMPONENT_REMOVAL_H
#define PHYSLIB_COMPONENT_REMOVAL_H

struct s_physlib_component;

/* Takes the component's joints, bodies and query volumes out of the physics world and detaches the
   listeners. The bodies remain in the component. A locked world defers removal of bodies and joints.
   A phantom is a volume that tracks the objects overlapping it and can push them. The objects in the
   component's phantoms wake up, and the list of overlaps is emptied. For phantoms that carry bipeds,
   removal clears each walking biped's carrier_object_index if it names this object.
   Components that track contacts discard their impacts and contacts. */
void __fastcall physlib_component_remove_from_world(s_physlib_component *component);

#endif
