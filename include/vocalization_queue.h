/* The queues in which the lines that units are about to say wait for their time. */

#ifndef VOCALIZATION_QUEUE_H
#define VOCALIZATION_QUEUE_H

struct s_vocalization_queue;

/* Allocates the two queues and the pool of 15 records in the game state, which is saved with the game. */
void __fastcall vocalization_queues_initialize(void);

/* Empties both queues and frees all records for a new map. */
void __fastcall vocalization_queues_initialize_for_map(void);

/* Removes the record of a line from the queue of its speaker's side and frees it. */
void __fastcall vocalization_queue_remove_record(long object_index, long node_index);

/* Clears both queues when a player's unit (value) dies. If the game is going back to its last checkpoint,
   only lines by this unit or meant for it are let in from then on. */
void __stdcall vocalization_on_player_death(long unit_index);

/* Marks this line for release, then marks each later reply whose parent is marked. This also catches
   replies to other lines already marked for release. */
void __fastcall vocalization_mark_chain_for_release(long node_index);

/* Removes all lines of a unit from the queue of its side. */
void __fastcall vocalization_queue_remove_speaker(long object_index);

/* Removes the lines from both queues that a deleted object was to say or that were meant for it. Only
   bipeds, vehicles, projectiles and creatures are looked up (types 0, 1, 5 and 12). */
void __fastcall vocalization_on_object_deleted(long object_index);

extern s_vocalization_queue *g_vocalization_queues;

#endif
