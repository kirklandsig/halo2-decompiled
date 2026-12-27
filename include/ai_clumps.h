/* Nearby actors on the same team form a clump and share a list of props, the objects they know about.
   Each actor tracks what it has noticed through its own prop references, as space permits.
   The clump also keeps a common alert state and decides when members may announce
   enemy sightings, searches and renewed contact with a target. */

#ifndef AI_CLUMPS_H
#define AI_CLUMPS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "globals.h"

enum
{
	k_cluster_word_shift = 5,
	k_cluster_bit_mask = 31
};

#define k_clump_outer_radius 6.0

enum e_clump_phase
{
	_clump_idle = 0,
	_clump_postcombat,
	_clump_alert,
	_clump_combat,
	k_clump_state_count
};

enum e_clump_side_losses
{
	_clump_moderate_losses = 0,
	_clump_light_losses = 1,
	_clump_heavy_losses = 2
};

// A walk over the clumps in g_clumps. An inactive AI has no clumps to visit.
struct s_clump_datum_walk
{
	s_data_datum_iterator iterator;
	long clump_index;
};

/* Starts a walk over all clumps. While AI is inactive, it leaves the iterator untouched.
   Check that AI is active before reading the iterator. */
static inline void clump_datum_walk_new(s_clump_datum_walk *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->iterator.data = g_clumps;
		iterator->iterator.index = NONE;
		iterator->iterator.datum_index = NONE;
	}
}

/* One group in g_clumps. The group keeps a common alert state and remembers sightings
   and losses even as its membership changes. */
struct s_clump
{
	short salt;
	byte unknown02[2];
	point3f center;
	short member_count;
	short team;
	long first_prop; /* Head in g_props, or NONE. */
	long first_actor_index; /* Head in g_actors, or NONE. */
	union
	{
		bool active;
		byte active_flag;
	};
	byte unknown1d;
	short update_wait_count; /* Used to give the longest waiting clump the next update. */
	long active_time; /* Game tick used to compare inactive clumps when reclaiming props. */
	short minimum_prop_priority;
	short state; /* e_clump_phase */
	long state_time; /* Game tick when the phase began. Squad orders can reset it to zero for idle. */
	real prop_priority_range; /* Distance scale for scoring props. At least 50 world units. */
	bool has_seen_enemy;
	byte unknown31[3];
	long last_enemy_sighting_time; /* Game tick, or NONE before the first sighting. */
	long last_player_contact_time; /* Game tick used to postpone cleanup, or NONE before first contact. */
	/* Requests a cleanup check. Scripts can withdraw a member's eligibility without
	   clearing this flag, so clump_cull_marked_actors checks each member again. */
	bool has_marked_actors;
	byte unknown3d;
	union
	{
		word casualty_count;
		short signed_casualty_count;
	};
	long last_grenade_throw_time; /* Game tick recorded when a member starts a throw. */
	byte unknown44[8];
	long last_provocation_time; /* Game tick, or NONE before the first provocation. */
};
CHECK_SIZE(s_clump, 0x50);
CHECK_OFFSET(s_clump, salt, 0x0);
CHECK_OFFSET(s_clump, last_provocation_time, 0x4c);
CHECK_OFFSET(s_clump, member_count, 0x10);
CHECK_OFFSET(s_clump, team, 0x12);
CHECK_OFFSET(s_clump, first_actor_index, 0x18);
CHECK_OFFSET(s_clump, active_flag, 0x1c);
CHECK_OFFSET(s_clump, update_wait_count, 0x1e);
CHECK_OFFSET(s_clump, state, 0x26);
CHECK_OFFSET(s_clump, prop_priority_range, 0x2c);
CHECK_OFFSET(s_clump, has_seen_enemy, 0x30);
CHECK_OFFSET(s_clump, last_enemy_sighting_time, 0x34);
CHECK_OFFSET(s_clump, last_player_contact_time, 0x38);
CHECK_OFFSET(s_clump, has_marked_actors, 0x3c);
CHECK_OFFSET(s_clump, signed_casualty_count, 0x3e);

/* The same iterator visits a clump's actors, a clump's props or the references of an actor or prop. */
struct s_iterator
{
	long index; /* Most recent entry returned. */
	long next; /* NONE at the end. */
};

/* Return the index of the shared prop whose object index equals object_index, or NONE.
   A prop for another creature in the same swarm does not match. */
long clump_find_object_prop(long clump_index, long object_index);

/* Start at the first member. clump_advance_member_walk returns each actor in turn. */
void clump_actor_iterator_begin(long clump_index, s_iterator *iterator);

/* Returns true if the actor may announce a search. The actor needs a clump and a live target
   whose search outcome has not been announced. For enemies of the players, no other actor
   on their side may have contact with the target. A side can include several teams, as
   defined by ai_team_get_side. Other clumps wait for a second without player gunfire and
   for members to lose contact with their targets. An actor that has just lost a target
   still counts as having contact with it. */
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);

/* Update clump membership, shared props and alertness on a schedule.
   Active clumps drop invalid props each tick. Once a second all clumps regroup.
   On other tenth-second ticks, the first active clump whose wait count matches the
   previous maximum updates its props and state. */
void __fastcall clump_update_all();

/* Refresh active clumps and assign awake actors to the best fitting clump on their team.
   Try to create a clump if none fits. Remove empty clumps and check marked actors for cleanup.
   An awake actor stays if a player is nearby or can see it. */
void __fastcall clump_regroup_all();

/* Count members at each threat level. Enter the highest state that qualifies.
   If no higher state qualifies, let the current state decide whether to drop back. */
void __fastcall clump_evaluate_alertness(long clump_index);

/* Mark the clump active and restore the default minimum prop priority. */
void __fastcall clump_wake(long clump_index);

/* Records player contact for clump_cull_marked_actors, delaying cleanup for 10 seconds.
   A player less than 25 units away counts if a member has full or partial sight of the player
   or tracks the player at the remembered threat level (_threat_remembered) or higher. */
void __fastcall clump_record_player_contact(long clump_index);

/* Notes the time at which a member starts a grenade throw. */
void __fastcall clump_record_grenade_throw(long clump_index);

/* Return true if the actor may report finding its target again.
   An actor without a clump always may. Otherwise no other actor on its side may
   have contact with the target. */
bool __fastcall clump_can_announce_reacquisition(long clump_index, long actor_index, long prop_index);

/* Takes an actor out of the clump. The actor keeps its prop references, but they no longer belong to the
   props of the clump. */
void __fastcall clump_detach_member(long clump_index, long actor_index);

/* Report hostility and whether this is the clump's first enemy. Only a new enemy sighting
   can prompt a callout. Players and immediate sightings bypass the five-second gap and combat check. */
void __fastcall clump_record_enemy_sighting(
	long prop_index, long clump_index, bool immediate, bool *is_enemy, bool *first_enemy, bool *should_announce);

/* Compare casualties with the current member count across the whole side.
   Losses below 20 percent are light, below 80 percent moderate and the rest heavy. */
long __fastcall clump_classify_side_losses(long clump_index);

/* Returns the index of the actor's reference to the object or its swarm, or NONE if none is available.
   The caller must supply a biped, vehicle, projectile or creature. If the clump lacks the prop,
   this function tries to create and share it. It applies the supplied priority after allocation.
   If the prop already exists, it only looks for the actor's reference. It does not create a missing one. */
long __fastcall clump_ensure_actor_prop_reference(long object_index, long actor_index, short priority);

/* Adds the actor to the clump. The caller must first detach the actor from any previous clump.
   The actor keeps references to noticed objects if the clump has a prop for the object or its swarm.
   It drops other references and gets missing ones as space allows. */
void __fastcall clump_enroll_member(long clump_index, long actor_index);

/* Removes props for an object being deleted. Call while the object record still exists.
   If another creature in its swarm remains, that creature replaces it in the prop and its references.
   Props and tracking records forget a deleted vehicle. */
void __fastcall clump_on_object_deleted(long object_index);

#endif
