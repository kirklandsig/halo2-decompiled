/* Takes the bodies, joints and query volumes of an object's physics component out of the physics world. */

#ifndef HAVOK_COMPONENT_REMOVAL_H
#define HAVOK_COMPONENT_REMOVAL_H

struct s_havok_component;

/* Detaches listeners, wakes objects inside phantoms and clears their overlaps. A phantom that
   carries bipeds also clears this object's carrier link on walking bipeds it carries. Components
   that track contacts discard their impacts and contacts. The bodies remain in the component. */
void __fastcall havok_component_remove_from_world(s_havok_component *component);

#endif
