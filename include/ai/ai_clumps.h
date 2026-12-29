/* Nearby actors on the same team form a clump and share a list of props. A prop is their shared record
   of one object or swarm (s_ai_prop in props.h).
   Each actor tracks what it has noticed through its own prop references, as space permits.
   The clump also keeps a common alert state and decides when members may announce
   enemy sightings, searches and renewed contact with a target.
   s_clump is the record of one clump. clump_update_all keeps them all up to date. */

#ifndef AI_CLUMPS_H
#define AI_CLUMPS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "globals.h"

/* A cluster is a region of the map. A set of clusters is an array of 32-bit words with one bit per cluster. */
enum
{
	k_cluster_word_shift = 5,
	k_cluster_bit_mask = 31
};

/* An actor fits a clump with members up to this many world units from its center. */
#define k_clump_outer_radius 6.0

/* How alert a clump is (s_clump::state). One member at _threat_recently_seen or higher puts it into combat.
   Otherwise _threat_position_checked or higher puts it on alert. Even _threat_search_complete keeps it
   on alert or brings it down from combat to alert. Below that, combat and alert give way to postcombat.
   After more than 30 seconds in postcombat, the clump returns to idle. */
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
	/* True while a member is awake, as of the last check by clump_refresh_activity. */
	union
	{
		bool active;
		byte active_flag;
	};
	byte unknown1d;
	short update_wait_count; /* The first active clump matching the previous maximum wait gets the update. */
	long active_time; /* Last game tick counted as active, updated by clump_refresh_activity. It ranks inactive clumps for prop removal and identifies the oldest clump for reuse. */
	/* The clump's own update drops props below this priority and adds none below it. It rises when g_props is full.
	   Waking the clump resets it to k_prop_default_priority (props.h). */
	short minimum_prop_priority;
	short state; /* e_clump_phase */
	long state_time; /* Game tick when the state began. A merge that raises the state copies the other clump's tick. Squad orders can reset it to zero for idle. */
	real prop_priority_range; /* Distance scale for scoring props. At least 50 world units. */
	bool has_seen_enemy;
	byte unknown31[3];
	long last_enemy_sighting_time; /* Last enemy sighting tick or NONE. Survives a reset of has_seen_enemy. */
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
	long last_grenade_throw_time; /* Tick when a unit accepts a grenade throw request. */
	byte unknown44[8];
	long last_provocation_time; /* Game tick when a Grunt creates a joint to provoke an Elite, before the Elite accepts,
	   or when either actor leaves the encounter. The initial value is NONE.
	   Grunts in the clump wait more than 30 seconds after it before they start another
	   (actor_behavior_provoke_ally.cpp). */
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

/* Start at the first member. clump_actor_iterator_step returns each actor in turn. */
void clump_actor_iterator_begin(long clump_index, s_iterator *iterator);

/* Returns true if the actor may announce a search. It needs a clump, a target whose body is not marked depleted
   and an unannounced outcome. For enemies of the players, no other actor on their side may have contact with that
   object. A side can include several teams. Other clumps need a second since each player's last recorded shot
   and no member in contact with its target. Contact includes targets just lost. */
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);

/* Updates clump membership, props and alertness. Active clumps drop invalid props each tick.
   Once a second, regroups awake actors and checks all clumps for cleanup. On other tenth-second
   ticks, the first active clump matching the previous maximum wait updates its props and state. */
void __fastcall clump_update_all();

/* Refreshes active clumps and assigns awake actors to the best fitting clump on their team.
   Tries to create one if none fits. Removes empty clumps and checks marked actors for cleanup.
   Spares awake actors less than 15 units from a player or whose units appear visible to one. */
void __fastcall clump_regroup_all();

/* Count members at each threat level. Enter the highest state that qualifies.
   If no higher state qualifies, let the current state decide whether to drop back. */
void __fastcall clump_evaluate_alertness(long clump_index);

/* Mark the clump active and restore the default minimum prop priority. */
void __fastcall clump_wake(long clump_index);

/* Records player contact, postponing cleanup until more than 10 seconds have passed.
   A player at a recorded distance under 25 units counts if a member has full or partial
   sight of the player or tracks the player at threat level _threat_remembered or higher. */
void __fastcall clump_record_player_contact(long clump_index);

/* Records when a member's unit accepts a grenade throw request.
   Does nothing if clump_index is NONE. */
void __fastcall clump_record_grenade_throw(long clump_index);

/* Returns true if the actor may report finding its target again. An actor without a clump
   always may. Otherwise nobody else on its side may perceive the target or have just lost it.
   Other clumps must match the exact object, even within a swarm. */
bool __fastcall clump_can_announce_reacquisition(long clump_index, long actor_index, long prop_index);

/* Takes an actor out of the clump. The actor keeps its prop references, but they no longer belong to the
   props of the clump. */
void __fastcall clump_detach_member(long clump_index, long actor_index);

/* Reports hostility, first enemy status and whether to announce the sighting.
   Only a newly seen enemy can count as first or prompt a callout. Each restarts the timer.
   Players and immediate sightings bypass the usual checks for a state below combat
   and a gap of more than five seconds since any previous sighting. */
void __fastcall clump_record_enemy_sighting(
	long prop_index, long clump_index, bool immediate, bool *is_enemy, bool *first_enemy, bool *should_announce);

/* Rates casualties against current membership across the side. Losses below 20 percent
   are light, below 80 percent moderate and the rest heavy. No members means heavy losses. */
long __fastcall clump_classify_side_losses(long clump_index);

/* Returns the index of the actor's reference to the object or its swarm, or NONE if none is available.
   The caller must supply a biped, vehicle, projectile or creature. If the clump lacks the prop,
   this function tries to create and share it. It applies the supplied priority after allocation.
   If the prop already exists, it only looks for the actor's reference. It does not create a missing one. */
long __fastcall clump_ensure_actor_prop_reference(long object_index, long actor_index, short priority);

/* Adds the actor to the clump. Detach it from any previous clump first.
   The actor keeps references to noticed objects with a matching object or swarm prop,
   drops the rest and gets missing references as space allows. */
void __fastcall clump_enroll_member(long clump_index, long actor_index);

/* Updates props and references before the object record disappears. Call while it still exists.
   Removes matching props unless a swarm mate can replace the creature. Surviving references
   to it get the replacement's index or NONE. For nonunits, stops after the first affected
   prop per clump. Props and tracking records forget a deleted vehicle. */
void __fastcall clump_on_object_deleted(long object_index);

#endif
