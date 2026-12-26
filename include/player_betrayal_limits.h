/* Local players share a betrayal score and a boot count in saved preferences.
   The network configuration sets the limits and how quickly each falls. */

#ifndef PLAYER_BETRAYAL_LIMITS_H
#define PLAYER_BETRAYAL_LIMITS_H

/* Resets the timers without clearing the saved counters. */
void player_betrayal_timers_initialize(void);

/* With a local controller, reduces each positive counter by one when its interval has passed.
   Only the first active local controller can lose its betrayal mark here. */
void __fastcall player_betrayal_limits_update(void);

/* Kills, assists and boots ignore NONE and players without a local controller.
   A team kill adds one to the whole part of the betrayal score, restarts its timer and marks
   the player's slot if the new score reaches the threshold. */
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
