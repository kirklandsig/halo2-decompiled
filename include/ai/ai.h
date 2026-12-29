/* The AI keeps track of players, actors (the AI characters), squads and flocks on the map.
   Character tags supply behavior settings for new actors. Effects can ask the AI to spawn
   swarms. A swarm is a group of creatures controlled by one actor.
   Nearby teammates form a clump and share records of known objects called props.
   The AI handles damage reports and checks for friendly fire and threats that prevent
   a checkpoint or a cooperative respawn.
   It also borrows temporary memory and lists actors and squads the game can remove to make room. */

#ifndef AI_H
#define AI_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Flags that ask for an animation mode, as indices in s_actor_view::animation_mode_flags.
   A mode in requested_animation_mode wins over both. Skip idle turn wins over retreat. */
enum e_actor_animation_mode_request
{
	_actor_mode_request_retreat = 0,
	_actor_mode_request_skip_idle_turn = 1
};

enum e_ai_importance_kind
{
	_ai_importance_kind_squad = 0,
	_ai_importance_kind_actor = 1
};

enum { k_maximum_ai_importance_entries = 0x100 };

/* A candidate for removal from the map. Its kind tells which pool holds the index. */
struct s_ai_importance_entry
{
	byte kind;
	long index; /* Actor datum index or squad slot number. */
	long importance; /* Game tick when the actor fell asleep or the squad last woke up. */
};
CHECK_SIZE(s_ai_importance_entry, 0xc);
CHECK_OFFSET(s_ai_importance_entry, index, 4);
CHECK_OFFSET(s_ai_importance_entry, importance, 8);

/* The garbage collector takes the oldest entries first, actors before squads on a tie. */
struct s_ai_importance_list
{
	short count;
	short next_entry_index;
	s_ai_importance_entry entries[k_maximum_ai_importance_entries];
};
CHECK_SIZE(s_ai_importance_list, 0xc04);
CHECK_OFFSET(s_ai_importance_list, entries, 4);

struct s_ai_assault_state;
struct s_ai_player;
union vector3f;
union point3f;
struct transform4x3f;
struct s_ai_capsule_view;
struct s_record_pool;

extern s_record_pool *g_joint_command_scripts;
extern s_record_pool *g_ai_flock_pool;
extern s_ai_assault_state *g_ai_assault_state; /* Actors on the map share one assault. */
extern short g_ai_event_audible_source_cluster; /* Cluster (region of the map) for which the AI last built its mask of clusters that sound can reach, or NONE. */

/* AI searches can borrow this buffer in two halves. */
extern byte *g_visibility_query_buffer;
extern bool g_visibility_query_buffer_borrowed;

/* Free all AI player slots and cancel seat reservations. */
void __fastcall ai_players_reset(void);

/* Gives a campaign player the first free AI record, if any. */
void __fastcall ai_player_add(long player_index);

/* Returns the player's slot in g_ai_player_records or NONE if no slot matches.
   Passing NONE finds the first free slot. */
short __fastcall ai_player_index_get(long player_index);

/* Returns the player's AI record or NULL if no record matches.
   Passing NONE finds the first free record. */
s_ai_player *__fastcall ai_player_get(long player_index);

/* Cancel every player reservation for a seat in the deleted vehicle. */
void __fastcall ai_players_unit_deleted(long unit_index);

/* While AI is active, passes the damage impulse direction and strength to the unit's actor, if any. */
void __fastcall ai_on_unit_damage_impulse(long unit_index, real shake, vector3f const *direction);

/* Returns true for a player-controlled unit whose team is not hostile to the actor's team.
   On success, notify asks a seated actor to give up its vehicle seat. Refusal leaves the result unchanged. */
bool __fastcall ai_unit_is_friendly_player(long unit_index, long actor_index, bool notify);

/* Returns the index of the unit credited with the damage, or NONE if the object is missing or is not a unit.
   The gunner gets credit if credit_gunner is set and a gunner is present.
   Otherwise the driver gets credit, or the unit itself if it has no driver. */
long __fastcall ai_resolve_damage_source(long object_index, bool credit_gunner);

/* Clears the mask for count clusters, marks those with awake actors and always returns true.
   Inactive AI leaves the mask empty. Disabling updates alone does not. */
bool __fastcall ai_build_actor_cluster_mask(dword *mask, short count);

/* Return the minimum smoothed threat needed to speak a line. Dialogue levels 1 through 8
   select thresholds in the AI globals. e_dialogue_threat_level in ai.cpp names the levels.
   Return zero for other levels or missing settings. */
real __fastcall ai_get_threat_threshold(short threat_level);

/* Clamp the one-second probability to [0, 1] and return the equivalent chance per game tick. */
real __fastcall ai_probability_per_tick(real fraction);

/* Returns the controlling parent if it is a vehicle, otherwise the original object. */
long __fastcall ai_resolve_vehicle_parent(long object_index);

/* Allocates everything the AI keeps in the game state. */
void ai_allocate_game_state(void);

/* If active, unlinks creatures from their swarms, invalidates the map pools and shuts down the AI. */
void ai_dispose_from_old_map(void);

/* Asks riders on the player's vehicle or biped to dismount immediately
   if their actors' level section (structure BSP) differs from bsp_index. */
void __fastcall ai_dismount_other_bsp_riders(long player_index, short bsp_index);

/* Clears the flocks when the game leaves a section of the level (structure BSP) while the AI is active. */
void ai_clear_structure_flocks(void);

/* Borrow one of two scratch buffers or return NULL if both are in use. */
byte *__fastcall ai_scratch_buffer_get(void);

/* Takes a scratch buffer back. After the last one the memory returns to its owners. */
void __fastcall ai_scratch_buffer_release(byte *address);

/* Lists sleeping unassigned actors and inactive squads with units, oldest first.
   Fills the list with actors first, skipping entries without a recorded time.
   Ignores level and size. The list is empty while the AI is inactive. */
void __stdcall ai_importance_list_build(long level, s_ai_importance_list *list, long size);

/* Writes the object's AI position. Bipeds, vehicles and creatures use the body marker
   or the first model node. Other unattached physics objects use the main body's center
   of mass or, without a main body, the object's position. Others use the bounding sphere's center. */
void __fastcall ai_object_get_position(long object_index, point3f *position);

/* Forwards an effect's request to spawn creatures if the AI is active and character_index defines a swarm. */
void __fastcall ai_spawn_swarm_from_effect(
	long character_index, long event_duration_ticks, long source_object_index, long node_index,
	real minimum_speed, real maximum_speed, transform4x3f const *matrix);

/* Returns true if an enemy blocks a checkpoint and writes its unit index, which can be NONE
   for a swarm. On failure, leaves the output unchanged. */
bool __fastcall ai_has_checkpoint_threat(long *unit_index);

/* Returns true if an enemy threatens any player enough to block a cooperative respawn. */
bool __fastcall ai_is_respawn_blocked(void);

/* While the AI is active, tracks shots that fall short of a biped actor's target
   during its current stationary burst. Ignores projectiles with aims_with_gravity set.
   hit_object_index is the object struck, or NONE. */
void __stdcall ai_on_projectile_impact(long projectile_index, long hit_object_index);

/* Starts the AI for a new map. Clears the map records, rebuilds the campaign player records
   and loads the scenario's squads. In multiplayer the AI stays off. */
void ai_reset_map_state(void);

/* Returns the number of friendly fire capsules written. Takes up to maximum_count
   from other clump bipeds on foot, then nonhostile bipeds perceived on foot with body vitality left.
   Unless the player team is hostile, allow one extra capsule per player outside the actor's
   vehicle. Player capsules can duplicate earlier ones and exceed maximum_count. */
short __stdcall ai_collect_friendly_fire_capsules(
	long actor_index, short maximum_count, s_ai_capsule_view *capsules);

/* Create an actor from a character tag and start its root behavior. Swarm controllers use the
   swarm root. Return the actor index or NONE on failure. */
long __stdcall actor_create(long definition_index);

/* Returns true if the shot from origin to origin + direction clears the friendly bipeds
   collected by ai_collect_friendly_fire_capsules, ignoring excluded_object.
   blocking_index, if supplied, gets the prop reference stored with the first blocking capsule
   in collection order, or NONE if the shot clears or the blocker has no reference.
   A clump capsule always gives NONE, even when the actor has a reference to that blocker. */
bool __fastcall ai_firing_line_is_clear(
	long actor_index, long excluded_object, point3f const *origin, vector3f const *direction,
	long *blocking_index);

/* Updates the team, hostility and alliance of each shared prop known to an awake actor.
   If the actor has its own tracking record for the prop, update its target score there. */
void __fastcall ai_refresh_prop_teams(void);

#endif
