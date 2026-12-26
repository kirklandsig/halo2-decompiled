/* Tells whether a walking biped is in the air, which keeps its physics body from going to sleep. */

#ifndef BIPED_AIRBORNE_WALKER_H
#define BIPED_AIRBORNE_WALKER_H

/* Uses biped_is_airborne, including its delay, but accepts only walking physics. */
bool __fastcall biped_walker_is_airborne(long object_index);

#endif
