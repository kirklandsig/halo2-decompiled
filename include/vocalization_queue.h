/* The two sides schedule dialogue independently and share a pool of spoken lines. */

#ifndef VOCALIZATION_QUEUE_H
#define VOCALIZATION_QUEUE_H

struct s_vocalization_queue;

extern s_vocalization_queue *g_vocalization_queues;

/* Allocates the two queues and the pool of 15 records in the game state, which is saved with the game. */
void __fastcall vocalization_queues_initialize(void);

/* Empties both queues and frees all records for a new map. */
void __fastcall vocalization_queues_initialize_for_map(void);

/* Free the line only if it is in the speaker's queue. NONE leaves the queue alone. */
void __fastcall vocalization_queue_remove_record(long object_index, long node_index);

/* Clears both queues when a player's unit dies. If the game is going back to its last checkpoint,
   only lines by this unit or meant for it are let in from then on. */
void __stdcall vocalization_on_player_death(long unit_index);

/* Marks this line for release, then marks each later reply in that queue whose parent is marked. This also catches
   replies to other lines already marked for release. */
void __fastcall vocalization_mark_chain_for_release(long node_index);

/* Removes all lines of a unit from the queue of its side. */
void __fastcall vocalization_queue_remove_speaker(long object_index);

/* When a biped, vehicle, projectile or creature is deleted, remove lines on either side that name it
   as speaker or subject. */
void __fastcall vocalization_on_object_deleted(long object_index);

#endif
