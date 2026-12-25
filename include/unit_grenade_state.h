/* Tells how far a unit's grenade throw has come. */

#ifndef UNIT_GRENADE_STATE_H
#define UNIT_GRENADE_STATE_H

/* Returns 0 for no throw, 1 when the throw has started, 2 with the grenade in the hand, and 3 once it has
   left the hand (or none could be made), until the throw animation ends. */
long __fastcall unit_action_get_grenade_state(long unit_index);

#endif
