/* The group assault, one state shared by the whole map. Casualties start it. It ends when its duration
   or the time without a sighting exceeds a limit. A new sighting can also end it after a long gap.
   A target just lost still counts as seen. While it is active, actors with a target can run the behavior in
   actor_behavior_group_assault.cpp. Actors call out its start and its end. */

#ifndef AI_ASSAULT_H
#define AI_ASSAULT_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	_assault_waiting = 0,
	_assault_active = 1,
	k_assault_speaker_count = 3,
	_character_assault_bit = 3 /* In the character's general settings. */
};

/* g_ai_assault_state tracks a single assault across participating actors on the map. */
struct s_ai_assault_state
{
	short phase;
	short phase_ticks; /* Time in the current phase, capped at 5000 ticks. */
	short unseen_ticks; /* Ticks without a perceived or just-lost target among participants, capped at 5000. */
	short eligible_actor_count; /* Actors still present whose character has the assault bit set. */
	short casualty_count; /* Eligible actors removed with count_casualty set since the last reset of the count. */
	short unknown0a;
	long last_casualty_time; /* Game tick, or NONE before a loss or after a long gap. */
	bool was_target_seen;
	byte unknown11;
	short speaker_delay_ticks[k_assault_speaker_count]; /* Each speaker counts down independently. Zero is idle. */
	long speaker_actor_indices[k_assault_speaker_count]; /* NONE if unassigned. The index can remain after the call. */
};

CHECK_SIZE(s_ai_assault_state, 0x24);
CHECK_OFFSET(s_ai_assault_state, eligible_actor_count, 0x6);
CHECK_OFFSET(s_ai_assault_state, casualty_count, 0x8);
CHECK_OFFSET(s_ai_assault_state, last_casualty_time, 0xc);
CHECK_OFFSET(s_ai_assault_state, speaker_delay_ticks, 0x12);
CHECK_OFFSET(s_ai_assault_state, speaker_actor_indices, 0x18);

/* Start the map in the waiting phase with no counted actors, casualties or pending calls.
   The reset leaves unseen_ticks and was_target_seen untouched. */
void __fastcall ai_assault_reset(void);

/* Updates the assault phase and delivers scheduled calls as their delays expire.
   Three counted losses start an assault. A gap of more than ten seconds breaks the run.
   The AI globals set the time limits for losing sight of the target and ending the assault.
   Without those timing settings the update does nothing. */
void __fastcall ai_assault_update();

#endif
