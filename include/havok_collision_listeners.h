/* Tracking bodies that fall asleep, contacts and moving platforms. An island is a group of bodies
   that wake and sleep together. Changes in overflow memory use can mark it for recovery. */

#ifndef HAVOK_COLLISION_LISTENERS_H
#define HAVOK_COLLISION_LISTENERS_H

struct s_havok_entity_release_queue;
class hkEntity;
struct s_havok_contact_alignment_test;
struct s_havok_island_overflow_state;
struct s_havok_island_entity_iterator;

extern bool g_havok_island_recovery_pending;

/* Drops the references to the bodies of the queue that were not released yet, and empties the queue. */
void __fastcall havok_release_queued_entities(s_havok_entity_release_queue *references);

/* Returns false only if the object is or was carried by a platform still in g_object_carrier_list. */
bool __cdecl havok_can_apply_shape_velocity(hkEntity *entity);

/* Accepts a contact within about 55 degrees of either face normal of the first surface (type 0x18) in the
   pair, or any contact without a surface. */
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

/* Starts with group and index set to NONE. Skips empty islands and returns false after the last body. */
bool __fastcall havok_island_entity_iterator_next(s_havok_island_entity_iterator *iterator);

#endif
