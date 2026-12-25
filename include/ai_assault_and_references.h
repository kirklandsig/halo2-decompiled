/* AI assault state, placed objects on paths and lists of references. */

#ifndef AI_ASSAULT_AND_REFERENCES_H
#define AI_ASSAULT_AND_REFERENCES_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { k_assault_speaker_count = 3 };

/* Eligible actors share phase 0 while waiting and phase 1 during the assault.
   unseen_ticks counts ticks without a target in sight. Each speaker waits
   for its own countdown to finish. */
struct s_ai_assault_state
{
	short phase;
	short phase_ticks;
	short unseen_ticks;
	short eligible_actor_count;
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

/* Creates a pool for reference lists. Each record is a header of 12 bytes (s_reference_list_entry) and
   size bytes of payload. Records of 32 bytes are also aligned to 32. */
s_record_pool *__fastcall reference_list_create_pool(char const *name, long size, long count);

/* Returns the index that path_bind_objects_to_bsp stored on a piece of scenery (type 6) or a machine (type
   7), or -1 for other objects. */
short __fastcall path_get_object_owner_index(long object_index);

/* Copies a new payload into the first reference with the requested key. */
void __fastcall reference_list_update_payload(
	s_record_pool *pool, long *head, long key, long size, void const *value);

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
