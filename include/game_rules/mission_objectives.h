/* Campaign scripts reveal or complete up to five objectives in order.
   The pause screen skips hidden objectives. Each visible objective has an empty box
   until the script marks it complete. */

#ifndef MISSION_OBJECTIVES_H
#define MISSION_OBJECTIVES_H

enum e_mission_objective_state
{
	_mission_objective_state_hidden,
	_mission_objective_state_shown,
	_mission_objective_state_completed,

	k_mission_objective_state_count
};

enum
{
	k_mission_objective_count = 5
};

/* Reserve one state per objective in the saved game. */
void mission_objectives_init();

/* Show hidden objectives through last_index inclusive. Ignore an index outside 0 to 4. */
void mission_objectives_reveal_through(long last_index);

/* Returns the objective's current state. An out-of-range index reads as hidden. */
long mission_objectives_state(long index);

/* Returns the string ID for "1" through "5" in the scenario's objective list.
   Supply an index from 0 to 4, where 0 selects "1". */
long mission_objectives_text_id(long index);

#endif
