/* When an object becomes inactive, it can leave ragdoll mode or rebuild its physics component. */

#ifndef HAVOK_OBJECT_DEACTIVATION_H
#define HAVOK_OBJECT_DEACTIVATION_H

/* Update the object's physics when it becomes inactive. The caller has already cleared the active flag in
   the object's header, and a rebuild records that state.
   A biped with an active ragdoll that uses ragdoll physics first leaves ragdoll mode, without a search for
   a clear spot. This rebuilds the bodies in the same component slot. For any object, check the component
   afterward and rebuild its bodies if they were built while the object was active. */
void __stdcall havok_object_on_deactivation(long object_index);

#endif
