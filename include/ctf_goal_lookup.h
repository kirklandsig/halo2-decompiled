/* Finds the team that a goal marker belongs to, for the message that a bomb was planted. */

#ifndef CTF_GOAL_LOOKUP_H
#define CTF_GOAL_LOOKUP_H

/* Returns the team whose goal the marker is, or -1. */
long __fastcall ctf_goal_get_team(long value);

#endif
