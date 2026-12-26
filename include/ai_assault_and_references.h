/* AI assault state, placed objects on paths and lists of references. */

#ifndef AI_ASSAULT_AND_REFERENCES_H
#define AI_ASSAULT_AND_REFERENCES_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	_assault_waiting = 0,
	_assault_active = 1,
	k_assault_speaker_count = 3,
	_character_assault_bit = 3 // In the character's general settings.
};

// A current or just-lost target on any participating actor resets the shared unseen timer.
struct s_ai_assault_state
{
	short phase;
	short phase_ticks;
	short unseen_ticks;
	short eligible_actor_count; // Actor creation counts characters with the assault bit set.
	short casualty_count;
	short unknown0a;
	long last_casualty_time;
	bool was_target_seen;
	byte unknown11;
	short speaker_delay_ticks[k_assault_speaker_count];
	long speaker_actor_indices[k_assault_speaker_count];
};

CHECK_SIZE(s_ai_assault_state, 0x24);
CHECK_OFFSET(s_ai_assault_state, eligible_actor_count, 0x6);
CHECK_OFFSET(s_ai_assault_state, casualty_count, 0x8);
CHECK_OFFSET(s_ai_assault_state, last_casualty_time, 0xc);
CHECK_OFFSET(s_ai_assault_state, speaker_delay_ticks, 0x12);
CHECK_OFFSET(s_ai_assault_state, speaker_actor_indices, 0x18);

struct s_path_object_counts;
struct s_record_pool;
/* Fills objects with the objects of the scenario's scenery, then of its machines, each in scenario order. */
long __fastcall path_collect_placed_objects(s_path_object_counts *counts, long *objects, long maximum_count);

/* Resets the assault at the start of a map. */
void __fastcall ai_assault_reset(void);

// The caller supplies the payload size. The pool adds a list header to each record.
s_record_pool *__fastcall reference_list_create_pool(char const *name, long record_size, long maximum_count);

// Returns the current BSP owner of placed scenery or a machine, or NONE.
short __fastcall path_get_object_owner_index(long object_index);

/* Copies a new payload into the first reference with the requested key. */
void __fastcall reference_list_update_payload(
	s_record_pool *pool, long *head, long key, long payload_size, void const *payload);

/* Three counted casualties start an assault. */
void __fastcall ai_assault_update();

/* Unlinks and frees the first reference with the requested key. */
void __fastcall reference_list_unlink_first_match(s_record_pool *pool, long *head, long key);

bool __fastcall reference_list_has_key(long *head, s_record_pool *pool, long key);

/* Releases every pooled reference starting at the supplied list index. */
void __fastcall reference_list_free(s_record_pool *pool, long index);

/* Binds placed scenery and machines to the BSP. */
void __fastcall path_bind_objects_to_bsp(short bsp_index);

#endif
