/* Local players share a betrayal score (decaying_level) and a boot count (decaying_count) in saved
   preferences. */

#ifndef PLAYER_BETRAYAL_LIMITS_H
#define PLAYER_BETRAYAL_LIMITS_H

void player_betrayal_timers_initialize(void);
void __fastcall player_betrayal_limits_update(void);

/* Adds one to the betrayal score when a local player has killed a teammate, and marks the player's slot
   when the score reaches the threshold. */
void __fastcall player_betrayal_record_kill(long player_index);

/* The score is truncated before and after adding the assist weight. The default weight of 0.5 adds no
   points, but the assist still restarts the decay timer and checks the slot threshold. */
void __fastcall player_betrayal_record_assist(long player_index);

/* Counts a boot that a local player asks for and restarts the time until the boot count falls. */
void __fastcall player_betrayal_record_boot(long player_index);

/* Whether the player has a gamepad on this console and the console has not booted too many betrayers
   lately (by default, 2 earlier boots are still allowed). */
bool __fastcall player_can_boot_betrayer(long player_index);

#endif
