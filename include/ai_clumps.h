/* Actors in a clump share a list of props, the objects they know about. Each actor also has
   its own reference to each prop so it can track what it has noticed. */

#ifndef AI_CLUMPS_H
#define AI_CLUMPS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

struct s_clump
{
	byte unknown0[4];
	point3f center;
	short member_count;
	short team;
	long first_prop;
	long first_actor_index;
	union { bool active; byte active_flag; };
	byte unknown1d;
	short update_wait_count;
	long active_time;
	short minimum_prop_priority;
	short state;
	long state_time;
	real prop_priority_range;
	union { byte has_seen_enemy; bool enemy_seen; };
	byte unknown31[3];
	long last_enemy_sighting_time;
	long last_player_contact_time;
	union { byte cleanup_pending; bool has_marked_actors; };
	byte unknown3d;
	union { word casualty_count; short signed_casualty_count; };
	long last_grenade_throw_time;
	byte unknown44[0xc];
};
CHECK_SIZE(s_clump, 0x50);
CHECK_OFFSET(s_clump, member_count, 0x10);
CHECK_OFFSET(s_clump, team, 0x12);
CHECK_OFFSET(s_clump, first_actor_index, 0x18);
CHECK_OFFSET(s_clump, active_flag, 0x1c);
CHECK_OFFSET(s_clump, update_wait_count, 0x1e);
CHECK_OFFSET(s_clump, prop_priority_range, 0x2c);
CHECK_OFFSET(s_clump, has_seen_enemy, 0x30);
CHECK_OFFSET(s_clump, last_enemy_sighting_time, 0x34);
CHECK_OFFSET(s_clump, last_player_contact_time, 0x38);
CHECK_OFFSET(s_clump, cleanup_pending, 0x3c);
CHECK_OFFSET(s_clump, signed_casualty_count, 0x3e);

/* The shared prop links the references held by individual actors. */
struct s_clump_prop
{
	byte unknown0[8];
	long object_index;
	byte unknownc[8];
	long next;
	long first_node;
	byte unknown1c[0x34 - 0x1c];
	bool was_search_result_announced;
	byte unknown35[0xc4 - 0x35];
};

/* Here next links entries in g_prop_references for the same prop across actors. */
struct s_clump_node
{
	byte unknown00[4];
	long actor_index;
	byte unknown08[0x14 - 0x8];
	long tracking_index;
	byte unknown18[0x24 - 0x18];
	short state;
	byte unknown26[0x34 - 0x26];
	long next;
	byte unknown38[0x3c - 0x38];
};
CHECK_OFFSET(s_clump_node, tracking_index, 0x14);

/* The same iterator visits a clump's actors, a clump's props or the references of an actor or prop. */
struct s_iterator
{
	long index;
	long next;
};

long clump_find_object_prop(long clump_index, long object_index);
void clump_actor_iterator_begin(long clump_index, s_iterator *iterator);
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);

/* The clump tallies each actor's threat level. */
struct s_clump_actor_view
{
	byte unknown0[0x80];
	long next_index;
	byte unknown84[0x2a4];
	short threat_level;
	byte unknown32a[0x338 - 0x32a];
	long prop_ref_index;
	byte unknown33c[0x888 - 0x33c];
};

/* Active clumps drop invalid props each tick. Once a second all clumps regroup. On other tenth-second
   ticks, the first active clump whose wait count matches the previous maximum updates its props and
   state. */
void __fastcall clump_update_all();

/* Updates the activity and the center of each active clump, puts every active actor into the clump that
   fits it best, then removes marked actors and empty clumps. */
void __fastcall clump_regroup_all();

/* Works out how many members are at each threat level and changes the clump's state. The highest state
   whose test passes is entered; if no higher one can be, the update of the current state decides. */
void __fastcall clump_evaluate_alertness(long clump_index);

void __fastcall clump_wake(long clump_index);

/* Records player contact for clump_cull_marked_actors, delaying cleanup for 10 seconds. A player less than
   25 units away counts if seen or tracked at threat level 4 or higher. */
void __fastcall clump_record_player_contact(long clump_index);

/* Notes the time at which a member starts a grenade throw. */
void __fastcall clump_record_grenade_throw(long clump_index);

/* An actor without a clump may always report finding its target again. Otherwise no other actor on its
   side may have contact with the target. */
bool __fastcall clump_can_announce_reacquisition(long clump_index, long actor_index, long prop_index);

/* Takes an actor out of the clump. The actor keeps its prop references, but they no longer belong to the
   props of the clump. */
void __fastcall clump_detach_member(long clump_index, long actor_index);

/* available reports hostility. */
void __fastcall clump_record_enemy_sighting(
	long prop_index, long clump_index, bool immediate, bool *available, bool *first, bool *notify);

/* Compares the casualties of all clumps on the clump's side with the number of their members. */
long __fastcall clump_classify_side_losses(long clump_index);

/* Returns the actor's reference to the object or its swarm, or NONE if no reference is available. If the
   clump lacks the prop, tries to create and share it, setting its priority to type after allocation. */
long __fastcall clump_ensure_actor_prop_reference(long object_index, long actor_index, short priority);

/* Drops unnoticed references and links the remaining ones to matching props, freeing unmatched references. */
void __fastcall clump_enroll_member(long clump_index, long actor_index);

/* Removes props for the deleted object. If another creature in its swarm remains, that creature replaces
   it in the prop and its references. Props and tracking records forget a deleted vehicle. */
void __fastcall clump_on_object_deleted(long object_index);

#endif
