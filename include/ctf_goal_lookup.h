/* Assault uses the goal marker to name the defending team in the bomb planted announcement. */

#ifndef CTF_GOAL_LOOKUP_H
#define CTF_GOAL_LOOKUP_H

/* Returns the team assigned to the first base with this marker in either goal slot, or NONE. */
long __fastcall ctf_goal_get_team(long marker_index);

#endif
