/* Which type of actor may lead which: every actor type names one type as its leader. */

#ifndef ACTOR_LEADER_TYPES_H
#define ACTOR_LEADER_TYPES_H

/* Tells whether the second actor is of the type that leads the type of the first. */
bool __fastcall actor_can_follow_type(long actor_index, long other_actor_index);

#endif
