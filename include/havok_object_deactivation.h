/* When an object becomes inactive, it can leave ragdoll mode or rebuild its physics component. */

#ifndef HAVOK_OBJECT_DEACTIVATION_H
#define HAVOK_OBJECT_DEACTIVATION_H

/* If the biped has an active ragdoll and uses ragdoll physics, exit without requesting placement.
   This can replace the component. Check the current component and rebuild it if made while the object was active. */
void __stdcall havok_object_on_deactivation(long object_index);

#endif
