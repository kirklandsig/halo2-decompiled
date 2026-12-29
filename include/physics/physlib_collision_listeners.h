/* Declares listeners for contacts and changes in body activity, tests for moving platforms and
   contact alignment, and operations for removing listeners from the world's callback lists.
   An island is a group of bodies that wake and sleep together. The iterator visits their bodies.
   Overflow memory is extra memory that physics borrows when its main pool runs short. A change in its
   use can mark an island for recovery, which can freeze or remove objects to free memory. */

#ifndef PHYSLIB_COLLISION_LISTENERS_H
#define PHYSLIB_COLLISION_LISTENERS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	_physlib_island_walk_active = 0,
	_physlib_island_walk_inactive = 1,
	_physlib_island_walk_all = 2
};

struct s_physlib_entity_release_queue;
class c_physlib_entity_view;
struct s_physlib_contact_alignment_test;
struct s_physlib_island_overflow_state;

struct s_physlib_island_entities
{
	byte unknown00[0x3c];
	c_physlib_entity_view **entities;
	long count;
};

struct s_physlib_world_islands
{
	byte unknown00[8];
	s_physlib_island_entities **active_islands;
	long active_island_count;
	long active_island_capacity_and_flags;
	s_physlib_island_entities **inactive_islands;
	long inactive_island_count;
};

/* Walks the bodies of the world's islands. world is the physics world, seen as its two lists of islands.
   island_index selects an island in the current list and body_index a body in that island.
   mode is one of the _physlib_island_walk_ values above. */
struct s_physlib_island_entity_iterator
{
	byte unused_walk_flag; // Every walk sets this to one and never reads it.
	bool visiting_inactive_islands;
	byte unknown02[2];
	long island_index;
	long body_index;
	s_physlib_world_islands *world;
	long mode;
};
CHECK_OFFSET(s_physlib_island_entities, entities, 0x3c);
CHECK_OFFSET(s_physlib_island_entities, count, 0x40);
CHECK_OFFSET(s_physlib_world_islands, inactive_islands, 0x14);
CHECK_SIZE(s_physlib_island_entity_iterator, 0x14);

struct s_physlib_bsp_contact_event;

/* The contact listener of the level's fixed body. It responds only to new contacts. For a contact with a
   moving surface of the level it can request a velocity modifier. */
class c_physlib_bsp_contact_listener
{
public:
	virtual void physlib_bsp_on_contact(s_physlib_bsp_contact_event *event);
	virtual void physlib_bsp_on_contact_removed(void *event) {}
	virtual void physlib_bsp_on_contacts_updated(void *event) {}
	virtual void unused_contact_callback(void *event) {}
};

struct s_physlib_island_collision_view;

/* Releases the collision agents of pairs with a fixed body when an island falls asleep, and tries to create
   missing agents when it wakes. A collision agent finds the contacts of one pair.
   The island's virtual table lists wake before sleep. The entity's table reverses that order. */
class c_physlib_island_listener
{
public:
	virtual ~c_physlib_island_listener();
	virtual void on_island_activated(s_physlib_island_collision_view *island);
	virtual void on_island_deactivated(s_physlib_island_collision_view *island);
};

/* The world's list of destruction listeners (c_physlib_world::destruction_listeners). detach clears the slot
   of a listener, which must be registered. The world closes the gaps in the list afterward. */
class c_physlib_world_destruction_listener_list
{
public:
	char world_fields_before_list[0x6c];
	void **entries;
	int entry_count;

	int find(void *entry) const
	{
		for (int i = 0; i < entry_count; i++)
		{
			if (entries[i] == entry)
			{
				return i;
			}
		}
		return -1;
	}

	void detach(void *callback);
};
CHECK_OFFSET(c_physlib_world_destruction_listener_list, entries, 0x6c);

/* The world's list of island listeners (c_physlib_world::island_activation_listeners). remove clears the slot
   of a listener, which must be registered, so that a callback can leave during notification. */
class c_physlib_world_island_listener_list
{
public:
	char world_fields_before_list[0x78];
	void **entries;
	int entry_count;

	int find(void *entry) const
	{
		for (int i = 0; i < entry_count; i++)
		{
			if (entries[i] == entry)
			{
				return i;
			}
		}
		return -1;
	}

	void remove(void *callback);
};
CHECK_OFFSET(c_physlib_world_island_listener_list, entries, 0x78);

extern bool g_physlib_island_recovery_pending;

/* Releases the remaining references to bodies that fell asleep during the step.
   Empties the queue and resets the last released index to NONE. */
void __fastcall physlib_release_queued_entities(s_physlib_entity_release_queue *queue);

/* Returns true if the body may sweep, that is, test the space it crosses in one physics step.
   Returns false only if the object is or was carried by a platform still in g_object_carrier_list. */
bool __cdecl physlib_entity_can_sweep(c_physlib_entity_view *entity);

/* Returns true if the contact is face-on to the first surface in the pair or neither shape is a
   surface, a collision polygon (_physlib_shape_type_surface). Transforms the cross product of two
   surface edges as a point, including translation, then normalizes it. Rejects the contact if the
   absolute dot product with the contact normal is below 0.577. */
bool __fastcall physlib_contact_is_face_on(s_physlib_contact_alignment_test *context);

/* Records the island and the overflow bytes in use before collision detection. */
void __cdecl physlib_collision_detection_begin_tracking(void *island);

/* Ends collision detection tracking and marks the island for cleanup by physlib_recover_pending_islands
   if overflow memory use changes. Even a decrease counts. */
void __cdecl physlib_collision_detection_end_tracking(s_physlib_island_overflow_state *island);

/* Records the first island and the overflow bytes in use before the merge. */
void __cdecl physlib_island_merge_begin_tracking(void *island);

/* Ends merge tracking and requests island recovery if overflow memory usage changed. */
void __cdecl physlib_island_merge_end_tracking(s_physlib_island_overflow_state *island);

/* Advances to the next body and returns true if the iterator now identifies a body.
   Start with island_index and body_index set to NONE and visiting_inactive_islands false.
   Mode _physlib_island_walk_active visits active islands, _physlib_island_walk_inactive inactive islands
   and _physlib_island_walk_all both, active first.
   The walk skips empty islands and returns false at the end. */
bool __fastcall physlib_island_entity_iterator_next(s_physlib_island_entity_iterator *iterator);

#endif
