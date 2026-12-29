/* An actor class can name a leader class to follow or leave it unset. */

#ifndef ACTOR_LEADER_TYPES_H
#define ACTOR_LEADER_TYPES_H

/* Returns true if the other actor's class is the leader type for this actor's class. */
bool __fastcall actor_can_follow_type(long actor_index, long other_actor_index);

#endif
