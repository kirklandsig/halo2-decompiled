/* Tells whether a walking biped is in the air, which keeps its physics body from going to sleep. */

#ifndef BIPED_AIRBORNE_WALKER_H
#define BIPED_AIRBORNE_WALKER_H

/* Holds only in the walking physics mode (1). biped_is_airborne alone also accepts a fallen body (mode 3). */
bool __fastcall biped_walker_is_airborne(long object_index);

#endif
