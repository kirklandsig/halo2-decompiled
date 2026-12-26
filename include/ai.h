/* The ai's shared state, its start and end for a map, its records of the players and the creation of
   actors. */

#ifndef AI_H
#define AI_H

#include "base_definitions.h"

struct s_ai_player;
union vector3f;
struct s_ai_importance_list;
union point3f;
struct transform4x3f;
struct s_ai_capsule_view;
struct s_record_pool;

void __fastcall ai_players_reset(void);

/* Gives a player a free record in the ai. It does so only in the campaign (state 1). */
void __fastcall ai_player_add(long player_index);

short __fastcall ai_player_index_get(long player_index);
s_ai_player *__fastcall ai_player_get(long player_index);

/* Cancels the seat reservation of each player whose unit was deleted. */
void __fastcall ai_players_unit_deleted(long unit_index);

/* Passes the direction and strength of a damage impulse to the actor controlling the unit. */
void __fastcall ai_on_unit_damage_impulse(long unit_index, real shake, vector3f const *direction);

/* Whether the unit is a player's and not hostile to the actor. If it is and notify is set, the actor is
   told to leave its vehicle seat to the player. */
bool __fastcall ai_unit_is_friendly_player(long unit_index, long actor_index, bool notify);

/* Credits damage to the gunner if credit_gunner is set and a gunner is present. Otherwise it credits the driver or,
   without a driver, the unit itself. Returns -1 if the object is missing or is not a unit. */
long __fastcall ai_resolve_damage_source(long object_index, bool credit_gunner);

/* Fills a mask with one bit for each of the count clusters, set where an active actor is. */
bool __fastcall ai_build_actor_cluster_mask(dword *mask, short count);

/* Returns the threat that a line of dialogue with this threat level needs, from the globals tag, or 0 when
   there is none. */
real __fastcall ai_get_threat_threshold(short index);

/* Converts the probability that something happens within a second to the one for a game tick. */
real __fastcall ai_probability_per_tick(real fraction);

/* Returns the controlling parent if it is a vehicle, otherwise the original object. */
long __fastcall ai_resolve_vehicle_parent(long object_index);

/* Allocates everything the ai keeps in the game state. */
void ai_allocate_game_state(void);

/* Switches the ai off at the end of a map: all its pools become invalid and the swarms let go of their
   creatures. */
void ai_dispose_from_old_map(void);

/* If the player is seated on a vehicle or biped, requests that riders whose actors belong to a BSP other
   than the one specified by value dismount (request 0x1e). */
void __fastcall ai_dismount_other_bsp_riders(long player_index, short value);

/* Deletes the flocks when a structure bsp is left. */
void ai_clear_structure_flocks(void);

/* Hands out one of the two scratch buffers, or null when both are in use. */
byte *__fastcall ai_scratch_buffer_get(void);

/* Takes a scratch buffer back. After the last one the memory returns to its owners. */
void __fastcall ai_scratch_buffer_release(byte *address);

/* Lists up to 256 sleeping unassigned actors and inactive squads with units for
   garbage_remove_next_ai_entry. */
void __stdcall ai_importance_list_build(long unused, s_ai_importance_list *list, long unused2);

/* The point where the ai looks at an object: the body marker of a biped, vehicle or creature (types 0, 1
   and 12), the center of mass of a loose physics object, otherwise the center. */
void __fastcall ai_object_get_position(long object_index, point3f *position);

/* Forwards an effect's request to spawn creatures if the AI is active and tag_index defines a swarm. */
void __fastcall ai_spawn_swarm_from_effect(
	long tag_index, long ticks, long object_index, long node_index, real lower, real upper,
	transform4x3f const *matrix);

/* If an enemy blocks a checkpoint, writes its unit index and returns true. */
bool __fastcall ai_has_checkpoint_threat(long *unit_index);

/* Tells whether an enemy threatens a player, so that the other player cannot respawn there in a
   cooperative game. */
bool __fastcall ai_is_respawn_blocked(void);

/* Lets the firing actor track shots that fall short of its target. */
void __stdcall ai_on_projectile_impact(long object_index, long target_index);

/* Starts the ai for a map with everything empty and the scenario's squads loaded. In multiplayer (state 2)
   it stays off. */
void ai_reset_map_state(void);

/* Counts and records other bipeds on foot in the actor's clump and nonhostile state 1 props on foot that
   are bipeds with body vitality left. */
short __stdcall ai_collect_friendly_fire_capsules(
	long actor_index, short maximum_count, s_ai_capsule_view *capsules);

/* Creates an actor of a character with all its fields at their start values and its first behavior running
   (0x72 for a swarm, 1 for others). */
long __stdcall actor_create(long definition_index);

/* Tells whether a shot from origin along direction (its full length) would pass all friends.
   excluded_object does not count. blocking_index, if given, gets the prop reference of the friend in
   the way, or -1. */
bool __fastcall ai_firing_line_is_clear(
	long actor_index, long excluded_object, point3f const *origin, vector3f const *direction,
	long *blocking_index);

/* Updates team, hostility and alliance for each prop known to an active actor. Only props with a tracking
   view get a new target score. */
void __fastcall ai_refresh_prop_teams(void);

extern s_record_pool *g_joint_command_scripts;
extern s_record_pool *g_ai_flock_pool;
extern void *g_ai_assault_state;
extern short g_ai_event_audible_source_cluster;
extern byte *g_visibility_query_buffer;
extern bool g_visibility_query_buffer_borrowed;

#endif
