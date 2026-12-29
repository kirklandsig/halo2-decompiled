/* Ends the active camouflage of a unit, for scripts, for actors, and for players whose time with it is up. */

#ifndef UNIT_ACTIVE_CAMOUFLAGE_H
#define UNIT_ACTIVE_CAMOUFLAGE_H

#include "base_definitions.h"

/* Strength lost per second at rate 1. */
#define k_unit_camouflage_fade_rate 0.25f

/* Ends the unit's active camouflage and starts fading it out. Clears _unit_camouflage_active_bit and
   _unit_extended_camouflage_bit, sets the main fade rate to rate * k_unit_camouflage_fade_rate and
   notifies the network for a replicated unit. From full strength the main fade takes four seconds
   divided by rate. Extended camouflage is a second flag with a fade of its own. player_extend_timed_effect
   turns it on when it restores a player's camouflage. The extended fade takes three seconds from full
   strength regardless of rate. */
void __fastcall unit_end_active_camouflage(long unit_index, real rate);

#endif
