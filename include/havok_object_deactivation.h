/* When an object becomes inactive, it can leave ragdoll mode or rebuild its physics component. */

#ifndef HAVOK_OBJECT_DEACTIVATION_H
#define HAVOK_OBJECT_DEACTIVATION_H

/* A fallen biped in physics mode 3 leaves ragdoll mode without a placement request. */
void __stdcall havok_object_on_deactivation(long object_index);

#endif
