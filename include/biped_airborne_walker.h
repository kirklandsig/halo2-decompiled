/* Tells whether a walking biped is in the air, which keeps its physics body from going to sleep. */

#ifndef BIPED_AIRBORNE_WALKER_H
#define BIPED_AIRBORNE_WALKER_H

/* Returns true when the biped uses walking physics and passes the airborne test.
   The test includes the delay in biped_is_airborne. */
bool __fastcall biped_walker_is_airborne(long object_index);

#endif
