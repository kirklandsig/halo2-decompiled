/* When an object becomes inactive, it can leave ragdoll mode or rebuild its physics component. */

#ifndef HAVOK_OBJECT_DEACTIVATION_H
#define HAVOK_OBJECT_DEACTIVATION_H

/* Update the object's physics when it becomes inactive.
   A biped with an active ragdoll that uses ragdoll physics first leaves ragdoll mode without a placement
   request. This rebuilds the bodies in the same component slot. For any object, check the component
   afterward and rebuild its bodies if they were built while the object was active. */
void __stdcall havok_object_on_deactivation(long object_index);

#endif
