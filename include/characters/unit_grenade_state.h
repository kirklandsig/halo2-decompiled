/* Tells how far a unit's grenade throw has come. */

#ifndef UNIT_GRENADE_STATE_H
#define UNIT_GRENADE_STATE_H

/* Returns the e_grenade_throw_state from unit_request_ticks.h. 0 means idle, 1 waiting to create
   the grenade, 2 in hand and 3 released or creation failed. An animated throw stays at 3 until
   the animation ends or the throw is interrupted. An immediate throw skips the animation and leaves
   the state at 3 until another throw or an interruption. */
long __fastcall unit_action_get_grenade_state(long unit_index);

#endif
