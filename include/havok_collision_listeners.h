/* Tracking bodies that fall asleep, contacts and moving platforms. An island is a group of bodies
   that wake and sleep together. Changes in overflow memory use can mark it for recovery. */

#ifndef HAVOK_COLLISION_LISTENERS_H
#define HAVOK_COLLISION_LISTENERS_H

enum
{
	_havok_island_walk_active = 0,
	_havok_island_walk_inactive = 1,
	_havok_island_walk_all = 2
};

struct s_havok_entity_release_queue;
class hkEntity;
struct s_havok_contact_alignment_test;
struct s_havok_island_overflow_state;
struct s_havok_island_entity_iterator;

extern bool g_havok_island_recovery_pending;

/* Releases the remaining references to bodies that fell asleep during the step.
   Empties the queue and resets the last released index to NONE. */
void __fastcall havok_release_queued_entities(s_havok_entity_release_queue *references);

/* Returns false only if the object is or was carried by a platform still in g_object_carrier_list. */
bool __cdecl havok_can_apply_shape_velocity(hkEntity *entity);

/* Accepts any contact without a surface (type 0x18). For the first surface in the pair, transforms
   the cross product of two edges as a point, including translation, then normalizes it.
   Rejects the contact if the absolute dot product with the contact normal is below 0.577. */
bool __fastcall havok_contact_is_face_on(s_havok_contact_alignment_test *context);

/* Records the island and the overflow bytes in use before collision detection. */
void __cdecl havok_narrow_phase_track(void *island);

/* Any change in overflow memory use during collision detection, even a decrease, marks the island for
   cleanup by havok_recover_pending_islands. */
void __cdecl havok_narrow_phase_end_tracking(s_havok_island_overflow_state *island);

/* Records the first island and the overflow bytes in use before the merge. */
void __cdecl havok_island_merge_begin_tracking(void *island);

/* Ends merge tracking and requests island recovery if overflow memory usage changed. */
void __cdecl havok_island_merge_end_tracking(s_havok_island_overflow_state *island);

/* Start with group and index set to NONE and visiting_inactive_islands false. Mode 0 visits active
   islands, 1 inactive islands and 2 both, active first. Skips empty islands and returns false at the end. */
bool __fastcall havok_island_entity_iterator_next(s_havok_island_entity_iterator *iterator);

#endif
