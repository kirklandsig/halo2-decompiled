/* Each side has a queue of lines that units are to say. The player's side and the other side schedule
   their lines independently but share a pool of records. ai_team_get_side assigns each speaker's team
   to a queue. */

#ifndef VOCALIZATION_QUEUE_H
#define VOCALIZATION_QUEUE_H

struct s_vocalization_queue;

extern s_vocalization_queue *g_vocalization_queues;

/* Allocates the two queues and the pool of 15 records in the game state, which is saved with the game. */
void __fastcall vocalization_queues_initialize(void);

/* Frees all records and resets both queues for a new map. This clears the cooldown for each line type
   and the filter that vocalization_on_player_death sets. */
void __fastcall vocalization_queues_initialize_for_map(void);

/* Removes and frees the record record_index if it is in the queue for the side of the unit object_index. The line's
   speaker can be another unit of that side. A record_index of NONE does nothing. */
void __fastcall vocalization_queue_remove_record(long object_index, long record_index);

/* Clears both queues when a player's unit dies. If the game is going back to its last checkpoint,
   both queues then accept only lines with this unit as speaker or subject. */
void __stdcall vocalization_on_player_death(long unit_index);

/* Marks this line for release, then marks each later reply in that queue whose parent is marked. This also catches
   replies to other lines already marked for release. */
void __fastcall vocalization_mark_chain_for_release(long record_index);

/* Removes all lines of a unit from the queue of its side. */
void __fastcall vocalization_queue_remove_speaker(long object_index);

/* Removes the lines on either side that name a deleted object as speaker or subject. Only bipeds, vehicles,
   projectiles and creatures trigger the search. */
void __fastcall vocalization_on_object_deleted(long object_index);

#endif
