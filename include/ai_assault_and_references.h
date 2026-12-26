/* Casualties and sightings govern when actors call out an assault.
   Pathfinding links placed objects to a BSP.
   Script object lists and cluster partitions keep references in pools, one list per key owner. */

#ifndef AI_ASSAULT_AND_REFERENCES_H
#define AI_ASSAULT_AND_REFERENCES_H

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
	long speaker_actor_indices[k_assault_speaker_count]; /* NONE for an unused speaker slot. */
};

CHECK_SIZE(s_ai_assault_state, 0x24);
CHECK_OFFSET(s_ai_assault_state, eligible_actor_count, 0x6);
CHECK_OFFSET(s_ai_assault_state, casualty_count, 0x8);
CHECK_OFFSET(s_ai_assault_state, last_casualty_time, 0xc);
CHECK_OFFSET(s_ai_assault_state, speaker_delay_ticks, 0x12);
CHECK_OFFSET(s_ai_assault_state, speaker_actor_indices, 0x18);

/* The current BSP assigns a pathfinding owner to scenery and machines at different offsets.
   The index selects the object's node table, or is NONE if there is no binding. */
struct s_pathfinding_object
{
	long definition_index;
	dword flags;
	byte unknown08[0xaa - 8];
	byte type;
	byte unknownab[0x130 - 0xab];
	short scenery_pathfinding_index;
	byte unknown132[0x1d4 - 0x132];
	short machine_pathfinding_index;
};

CHECK_OFFSET(s_pathfinding_object, type, 0xaa);
CHECK_OFFSET(s_pathfinding_object, scenery_pathfinding_index, 0x130);
CHECK_OFFSET(s_pathfinding_object, machine_pathfinding_index, 0x1d4);

struct s_path_object_counts;
struct s_record_pool;

/* Fill up to maximum_count slots in scenario order for scenery, then machines.
   Missing objects and BSP instance slots hold NONE. Return the full slot count, including
   BSP instances and slots beyond the end of the buffer. */
long __fastcall path_collect_placed_objects(s_path_object_counts *counts, long *objects, long maximum_count);

/* Start the map in the waiting phase with no counted actors, casualties or pending calls.
   The reset leaves unseen_ticks and was_target_seen untouched. */
void __fastcall ai_assault_reset(void);

/* Allocate maximum_count references. Each stores size bytes of payload after an s_data_reference header. */
s_record_pool *__fastcall reference_list_create_pool(char const *name, long size, long maximum_count);

/* Return the object's index in the current BSP's pathfinding owner table, or NONE.
   Only scenery and machines have such an index. */
short __fastcall path_get_object_owner_index(long object_index);

/* Copy payload_size bytes to the first matching key. Leave the list alone if the key is absent. */
void __fastcall reference_list_update_payload(
	s_record_pool *pool, long *head, long key, long payload_size, void const *payload);

/* Three counted losses start an assault. A gap of more than ten seconds breaks the run.
   The AI globals set the time limits for losing sight of the target and ending the assault.
   Without those timing settings the update does nothing. */
void __fastcall ai_assault_update();

/* Unlinks and frees the first reference with the requested key. */
void __fastcall reference_list_unlink_first_match(s_record_pool *pool, long *head, long key);

bool __fastcall reference_list_has_key(long *head, s_record_pool *pool, long key);

/* Free the list starting at index. NONE denotes an empty list. */
void __fastcall reference_list_free(s_record_pool *pool, long index);

/* Replace the pathfinding owners of placed scenery and machines for the new BSP. */
void __fastcall path_bind_objects_to_bsp(short bsp_index);

#endif
