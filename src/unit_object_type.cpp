// @flags /O2 /arch:SSE /Gr
/* UNIT_OBJECT_TYPE.CPP: the unit object type

The unit object type's callbacks (its definition at g_object_type_unit) and the unit
functions around them: unit placement, creation, update, seats, inventory,
weapons and grenades, melee, aiming, custom animations and scripting. Other
functions of the units are in files of their own (units.cpp,
unit_seat_entry_animation.cpp, unit_weapon_zoom.cpp, unit_view_scaling.cpp,
unit_eye_position.cpp, unit_weapon_queries.cpp, unit_script_queries.cpp,
unit_dual_wielding.cpp, object_surface_lighting.cpp, unit_active_camouflage.cpp). */

#include "base_definitions.h"
#include "globals.h"
#include "engine_peer.h"
#include "game_engine_shared_rules.h"
#include "data_array.h"
#include "real_math_types.h"
#include "bit_vector.h"
#include "units.h"
#include "unit_requests.h"
#include "object_markers.h"
#include "animation_playback_sampling.h"
#include "object_surface_lighting.h"
#include "sound_sources.h"
#include "object_iterator.h"
#include "havok_components.h"
#include "object_queries.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include "unit_weapon_views.h"
#include "vector_products.h"
#include "vector2f_normalize.h"
#include "unit_equipment.h"
#include "axis_rotation.h"
#include "object_tag_definitions.h"
#include "unit_motion.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

#define MIN(a, b) ((a) > (b) ? (b) : (a))

/* the last 0x24 bytes of a unit state (unit_control_state_set_defaults), kept at the unit's +0x1c8 */
struct s_unit_state_tail
{
	long target_object_index;
	long target_marker_index;
	long aimed_player_index;
	byte unknown0c[0x18 - 0xc];
	short aim_flags;
	byte unknown1a[2];
	real primary_aim_strength;
	real secondary_aim_strength;
};

/* clears a unit state tail: its floats, NONE indices and +0x18 */
inline void unit_state_tail_clear(s_unit_state_tail *tail)
{
	tail->primary_aim_strength = 0.0f;
	tail->secondary_aim_strength = 0.0f;
	tail->target_object_index = NONE;
	tail->target_marker_index = NONE;
	tail->aimed_player_index = NONE;
	tail->aim_flags = 0;
}

/* the unit (the object fields, then the unit's own; the fields read here) */
struct s_unit
{
	long definition_index;
	dword object_flags;
	byte unknown008[4];
	long next_sibling_index;
	long first_child_index;
	long parent_index;
	byte unknown018[0x28 - 0x18];
	long leaf_index;
	long cluster_and_bsp;
	point3f bounds_center;
	byte unknown03c[0x64 - 0x3c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	byte unknown094[0xaa - 0x94];
	byte type;
	byte unknownab[0xb4 - 0xab];
	long havok_component_index;
	byte unknownb8[0xc0 - 0xb8];
	word rigid_body_flags;
	short owner_team;
	long credited_player_index;
	long owner_object_index;
	byte unknowncc[0xd4 - 0xcc];
	long replication_entity_index;
	byte unknownd8[0xec - 0xd8];
	real body_vitality;
	real shield_vitality;
	real recent_shield_damage;
	real recent_body_damage;
	real lingering_shield_damage;
	real lingering_body_damage;
	byte unknown104[0x10a - 0x104];
	byte vitality_flags;
	byte unknown10b[0x12a - 0x10b];
	short animation_offset;
	long actor_index;
	long actor_slot_index;
	dword state_flags;
	short team;
	byte unknown13a[2];
	long player_index;
	long previous_player_index;
	byte unknown144[4];
	long input_buttons;
	long stance_name;
	vector3f facing_goal;
	vector3f aim_goal;
	vector3f aim_direction;
	vector3f aim_angular_velocity;
	vector3f look_goal;
	real look_direction;
	real unknown190;
	byte unknown194[4];
	vector3f look_angular_velocity;
	vector3f eye_target_point;
	vector3f throttle;
	char aiming_mode;
	byte unknown1bd[3];
	long primary_trigger_pull;
	long secondary_trigger_pull;
	s_unit_state_tail aim_target;
	long forced_button_ticks;
	long forced_buttons;
	byte death_delay_ticks;
	char weapon_drop_ticks;
	char first_eye_node_index;
	char second_eye_node_index;
	byte horizontal_aim_speed_fraction;
	byte unknown1f9;
	byte primary_fire_blend_ticks;
	byte secondary_fire_blend_ticks;
	short parent_seat_index;
	byte unknown1fe[0x208 - 0x1fe];
	real default_overlay_weight;
	byte unknown20c[0x210 - 0x20c];
	short weapon_set_version;
	char current_weapon_index;
	char next_weapon_index;
	short weapon_selection_version;
	char desired_primary_slot;
	char desired_secondary_slot;
	long weapon_object_indices[4];
	long last_weapon_ready_time[4];
	long equipment_index;
	char current_grenade_index;
	char next_grenade_index;
	char grenade_counts[2];
	char current_magnification_step;
	char desired_zoom_level;
	byte unknown242;
	byte aim_speed_fraction;
	long last_weapon_input_time;
	long driver_index;
	long gunner_index;
	long unknown250;
	long unknown254;
	byte seat_impulse_ticks;
	byte unknown259;
	short unknown25a;
	real seat_power[2];
	real flashlight_brightness;
	real flashlight_grace_time;
	real zoom_transition;
	point3f previous_ride_position;
	vector3f previous_ride_velocity;
	vector3f smoothed_ride_acceleration;
	vector3f local_ride_acceleration;
	long replicated_parent_index;
	short replicated_seat_index;
	byte unknown2a6[2];
	long replicated_player_index;
	long replicated_actor_index;
	real camouflage_strength;
	real extended_camouflage_fade;
	real camouflage_fade_rate;
	char camouflage_state;
	byte unknown2bd;
	short camouflage_ticks;
	byte unknown2c0[0x2c4 - 0x2c0];
	real crouch;
	word pending_damage_category;
	short damage_report_delay_ticks;
	real peak_recent_damage;
	long pending_attacker_index;
	long unknown2d4;
	real wander_angle;
	real wander_turn_rate;
	long death_time;
	real stun_strength;
	short stun_ticks;
	short recent_enemy_kill_count;
	long last_enemy_kill_time;
	byte unknown2f0[0x330 - 0x2f0];
	byte damage_codes[4];
	real boost_cycle_time;
	real boost_cooldown_time;
	short unknown33c;
	short animation_control_offset;
	short unknown340;
	short dialogue_offset;
	short unknown344;
	short actions_offset;
	byte biped_flags;
};

/* the 0x14 bytes of camera data a seat (+0x24) or a unit definition
   (+0xf0) holds */
struct s_unit_camera_data
{
	real forward_acceleration_scale;
	real sideways_acceleration_scale;
	real vertical_acceleration_scale;
	real action_limit;
	real attach_limit;
};

/* the field offsets the retail code reads */
#define UNIT_OFFSET_CHECK(field, offset) typedef char unit_offset_check_##field[offsetof(s_unit, field) == (offset) ? 1 : -1]
UNIT_OFFSET_CHECK(bounds_center, 0x30);
UNIT_OFFSET_CHECK(position, 0x64);
UNIT_OFFSET_CHECK(linear_velocity, 0x88);
UNIT_OFFSET_CHECK(type, 0xaa);
UNIT_OFFSET_CHECK(seat_power, 0x25c);
UNIT_OFFSET_CHECK(default_overlay_weight, 0x208);
UNIT_OFFSET_CHECK(aim_speed_fraction, 0x243);
UNIT_OFFSET_CHECK(crouch, 0x2c4);
UNIT_OFFSET_CHECK(flashlight_grace_time, 0x268);
UNIT_OFFSET_CHECK(zoom_transition, 0x26c);
UNIT_OFFSET_CHECK(aim_angular_velocity, 0x174);
UNIT_OFFSET_CHECK(credited_player_index, 0xc4);
UNIT_OFFSET_CHECK(lingering_body_damage, 0x100);
UNIT_OFFSET_CHECK(look_angular_velocity, 0x198);
UNIT_OFFSET_CHECK(primary_fire_blend_ticks, 0x1fa);
UNIT_OFFSET_CHECK(horizontal_aim_speed_fraction, 0x1f8);
UNIT_OFFSET_CHECK(havok_component_index, 0xb4);
UNIT_OFFSET_CHECK(recent_body_damage, 0xf8);
UNIT_OFFSET_CHECK(replication_entity_index, 0xd4);
UNIT_OFFSET_CHECK(vitality_flags, 0x10a);
UNIT_OFFSET_CHECK(actor_index, 0x12c);
UNIT_OFFSET_CHECK(player_index, 0x13c);
UNIT_OFFSET_CHECK(look_goal, 0x180);
UNIT_OFFSET_CHECK(aim_target, 0x1c8);
UNIT_OFFSET_CHECK(forced_button_ticks, 0x1ec);
UNIT_OFFSET_CHECK(parent_seat_index, 0x1fc);
UNIT_OFFSET_CHECK(weapon_object_indices, 0x218);
UNIT_OFFSET_CHECK(equipment_index, 0x238);
UNIT_OFFSET_CHECK(grenade_counts, 0x23e);
UNIT_OFFSET_CHECK(replicated_parent_index, 0x2a0);
UNIT_OFFSET_CHECK(camouflage_state, 0x2bc);
UNIT_OFFSET_CHECK(wander_angle, 0x2d8);
UNIT_OFFSET_CHECK(wander_turn_rate, 0x2dc);
UNIT_OFFSET_CHECK(local_ride_acceleration, 0x294);
UNIT_OFFSET_CHECK(last_enemy_kill_time, 0x2ec);
UNIT_OFFSET_CHECK(damage_codes, 0x330);
UNIT_OFFSET_CHECK(previous_player_index, 0x140);
UNIT_OFFSET_CHECK(first_eye_node_index, 0x1f6);
UNIT_OFFSET_CHECK(unknown25a, 0x25a);
UNIT_OFFSET_CHECK(death_time, 0x2e0);
UNIT_OFFSET_CHECK(dialogue_offset, 0x342);
UNIT_OFFSET_CHECK(stun_ticks, 0x2e8);
UNIT_OFFSET_CHECK(actions_offset, 0x346);
UNIT_OFFSET_CHECK(biped_flags, 0x348);

/* the unit's animation state, at the offset +0x12a holds */
struct s_unit_animation
{
	long channel_graph_tag_index;
	byte unknown04[2];
	short channel_animation_index;
	byte unknown08[0x68 - 0x8];
	long graph_tag_index;
	word flags;
	byte unknown6e[0x7c - 0x6e];
	long name;
};

struct s_unit_header
{
	byte unknown00[8];
	s_unit *unit;
};

#define UNIT_GET(index) (((s_unit_header *)g_object_headers->data)[(index) & 0xffff].unit)
#define UNIT_DEFINITION_GET(unit) (g_tag_instances[(unit)->definition_index & 0xffff].bytes)
#define UNIT_SEAT_COUNT(definition) (*(long *)((definition) + 0x1c8))
#define UNIT_SEATS(definition) (*(s_unit_seat_definition **)((definition) + 0x1cc))
#define UNIT_ANIMATION(unit) ((s_unit_animation *)((byte *)(unit) + (unit)->animation_offset))

/* UNIT_GET with the index masked before the header array is read: the
   lookups that address the header as offset + array (unit_weapon_set_advance, unit_update_ride_acceleration) */
static inline s_unit *unit_at_masked_index(long unit_index)
{
	long index = unit_index & 0xffff;
	s_unit_header *headers = (s_unit_header *)g_object_headers->data;

	return headers[index].unit;
}

/* a float rounded to an integer as the x87 does (fld, fistp) */
__forceinline long unit_round(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

/* the units among an object's children, with their seats (as damage.cpp) */
struct s_unit_child_iterator
{
	long object_index;
	long unit_index;
	short seat_index;
	long next_index;
};

struct s_damage_object;

void unit_create_starting_weapons(long unit_index);
void __stdcall vehicle_update_driver_and_gunner(long vehicle_index);
bool unit_rides_third_person_seat(long unit_index);
bool __stdcall unit_update_control_input(long unit_index);
bool __stdcall unit_update_weapon_control(long unit_index);
bool __stdcall unit_update_aim_and_look(long unit_index);
bool unit_fade_rider_presence(long unit_index);
bool unit_update_damage_timers(long unit_index);
void unit_dialogue_spoken_line_advance(long unit_index);
void unit_update_team(long unit_index);
void unit_camouflage_update(long unit_index);
void unit_update_light_toggle(long unit_index);
bool unit_animation_is_seat_entry(long unit_index);
void object_refresh_cluster_record(long object_index);
void object_list_update(long object_index, bool add, long delta);
void object_restore_damage_state(long object_index);
void biped_on_reanimation(long arg_159e6d_2);
void __stdcall object_request_deletion(long object_index);
void unit_remove_weapon_from_slot(long unit_index, long slot_index, long mode, bool flag);
bool biped_is_airborne(long object_index);
bool unit_request_dispatch(long unit_index, s_unit_request *request);
void unit_empty_weapon_slots(long unit_index);
void simulation_entity_mark_changed(long index, dword mask);
void unit_find_best_seat(long unit_index, long vehicle_index, long *object_index, short *seat_index, short *priority,
	real *distance, bool *flag);
bool unit_get_acceleration_frame(long unit_index, transform4x3f *matrix, s_unit_camera_data *camera);
void unit_action_interrupt(long unit_index, long type);
void unit_animation_stop_overlays(long unit_index);
void simulation_unit_remove_player(long unit_index);
bool simulation_unit_set_player(long unit_index, long player_index);
void simulation_unit_release_actor_slot(long unit_index);
bool simulation_unit_assign_actor_slot(long unit_index, long index);
bool weapon_can_dual_wield(long weapon_index);
bool unit_request_by_type(long unit_index, long type);
struct s_effect_owner;
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *data);
void weapon_magazine_set_rounds(long weapon_index, short rounds_loaded, short magazine_index, short rounds_total);
void item_take_out_of_inventory(long object_index);
void item_set_owner_unit(long object_index, long a);
void unit_toss_object(long unit_index, long name, long object_index, real scale);
short weapon_get_next_zoom_level(long weapon_index, short field_240);
bool weapon_has_zoom(long weapon_index);
bool unit_animation_get_current_names(long object_index, long *first, long *second);
void object_wake_with_parents(long object_index);
bool vehicle_seat_accepts_approach(long vehicle_index, long unit_index, short seat_index, point3f const *position,
	vector3f const *forward);
long character_vitality_settings_get(long index);
void unit_camouflage_switch(long unit_index, bool start);
void player_reset_weapon_selection(long player_index);
short __stdcall unit_find_next_weapon_slot(long unit_index, long state_name, short slot, short direction);
bool weapon_has_ammunition(long weapon_index);
bool actor_get_movement_direction(long actor_index, void *unknown);
void item_attach_to_unit_marker(long weapon_index, long unit_index, long parent_marker_name, long marker_name);
void ai_on_unit_damaged(long object_index, long unknown2d0, word unknown2c8, real unknown2cc, long a, bool b);
bool unit_has_weapon_definition(long unit_index, long definition_index);
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode);
void item_put_in_inventory(long weapon_index);
bool unit_action_active(long unit_index, long action_type);
byte unit_animation_supports_weapon(long unit_index, long unknown, long state_name, long action_name);
bool weapon_magazine_is_busy(long weapon_index, long magazine_index);
bool unit_animation_seek(long object_index, real time, bool from_end);
/* who is responsible for damage (damage.cpp) */
struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
	short unknown0a;
};

/* a damage event (0x88 bytes, damage.cpp) */
struct s_damage_event
{
	long definition_index;
	union
	{
		byte unknown04[4];
		dword flags;
	};
	s_damage_owner owner;
	long unknown14;
	long ignored_object_index;
	long leaf_index;
	short cluster_index;
	short unknown22;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	real unknown58;
	real unknown5c;
	real distance;
	real distance_scale;
	bool in_unknown_radius;
	byte unknown69[3];
	vector3f cone_direction;
	real unknown78;
	short material_index;
	short unknown7e;
	byte unknown80[4];
#if GAME_BUILD
	byte attack_category; /* a kind of damage and two flags: see damage.cpp */
#else
	bool attack_category;
#endif
	byte unknown85[3];
};

/* what damage did to an object (damage.cpp) */
struct s_damage_report
{
	byte damage_kind;
	byte unknown01[3];
	dword flags;
	long definition_index;
	s_damage_owner owner;
	vector3f direction;
	point3f origin;
	byte unknown30[4];
	real scale;
	real feedback_scale;
	long reaction_animation_index;
	short hit_node_index;
	byte unknown42[2];
	real body_damage;
	real shield_damage;
	real distance;
	long reaction_type;
};

extern s_damage_owner const *g_damage_owner_none;
void __stdcall object_mark_body_depleted(long object_index, s_damage_owner const *owner, bool notify_parent, bool unknown);
void object_mark_shield_depleted(long object_index);
void __stdcall unit_on_death(long unit_index, long object_index, point3f const *point, bool knocked, bool force);
void __stdcall object_refresh_nodes_and_bounds(long object_index);
bool __stdcall unit_play_damage_reaction(long unit_index, long type, short value, point2f const *direction);
void player_hint_on_grenade_pickup(long player_index);
void simulation_object_mark_changed(long object_index, dword mask);
void simulation_event_send_pickup_grenade(long unit_index, long definition_index);
long unit_get_player_index(long unit_index);
void equipment_play_object_pickup_sound(long equipment_index);
extern bool g_campaign_modifiers_active[16];
struct s_game_allegiance_globals;
extern s_game_allegiance_globals *g_game_allegiance_globals;
bool bit_vector_has_bit(const dword *flags, long bit);
struct s_time_entry;
struct s_player_request_globals;
extern s_player_request_globals *g_player_request_globals;
void player_request_history_record(s_time_entry *entries, short a, byte b);

/* a unit request type's handlers (unit_request_dispatch.cpp) */
typedef bool (__stdcall *t_unit_request_proc)(long unit_index, s_unit_request *request);
typedef bool (__stdcall *t_unit_request_update_proc)(long unit_index, long type);
typedef void (__stdcall *t_unit_request_end_proc)(long unit_index, long type);

struct s_unit_request_definition
{
	t_unit_request_proc perform;
	t_unit_request_update_proc update;
	t_unit_request_end_proc finished;
	t_unit_request_end_proc interrupted;
};

extern s_unit_request_definition *g_unit_request_definition_table[60];
point3f *object_get_world_position(long object_index, point3f *result);
struct s_small_index;
short havok_component_main_body_index(const s_small_index *data);
bool havok_component_rigid_body_keyframed(long rigid_body_index, s_havok_component *component);
struct s_vehicle_ray;
bool __stdcall collision_point_is_inside_solid(long flags, s_vehicle_ray const *ray, long ignore_object_index, long ignore_unit_index);
extern const long g_unit_seat_entry_animation_table[5];
bool unit_animation_get_start_matrix(long unit_index, long state_name, long action_name, long a, transform4x3f *matrix, bool flag);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
void game_engine_register_objective(long object_index, short value);
void __stdcall camera_effects_on_damage(long team, long definition_index, void *a, void *b, long c, real d, real e, bool f);
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);
void device_snap_position(long device_index, real value);
void breakable_surface_try_shatter(long unknown3c, long unknown59, s_damage_event *data, long unknown50);
void unit_get_eye_position(long unit_index, point3f *position);
real unit_vector3f_angle_between(vector3f const *a, vector3f const *b);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
void object_detach_from_parent(long object_index);
long point_raise_into_structure(long object_index, point3f *point);
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);
bool object_root_is_in_clusters(long object_index);
void __stdcall object_relink_attached_lights(long object_index, long a, long b, long c, bool d);
real vector3f_normalize_get_length(vector3f *v);
void __stdcall biped_get_aim_origin(point3f *point, long arg_159e6d_2, short mode, point3f const *origin,
	vector3f const *forward, real const *offsets);
void vehicle_get_ground_location(long vehicle_index, long *location, long *unknown3c0, point3f *point, long *unknown3c8,
	long *unknown3cc);
bool weapon_barrel_get_position(long weapon_index, short barrel_index, point3f *point);
void unit_update_ride_acceleration(long unit_index);
struct s_damage_report;
bool unit_animation_has_action(long unit_index, long mode, long set);
void biped_start_stun(long arg_159e6d_2);
real unit_get_boost_fraction(long object_index);
bool __stdcall weapon_get_function_value(long weapon_index, long name, real *value, bool *active);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
void matrix4x3_from_forward_and_up(transform4x3f *out, vector3f const *forward, vector3f const *up);
extern vector3f *g_real_math_right3d;
extern vector3f *g_real_math_down3d;
void __stdcall object_attach_by_markers(long parent_index, long marker_name, long object_index, long a);
void item_stand_upright(long object_index);
void random_vector_in_cone(dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);
void item_apply_impulse(vector3f const *impulse, long item_index, bool flag);
point3f *object_get_center_of_mass(long object_index, point3f *result);
bool __stdcall object_move_out_of_wall(long object_index, point3f const *point, long ignore_unit_index);

/* the globals of g_light_globals (hs_game_evaluators.cpp) */
struct s_light_globals
{
	bool is_switched_on;
	byte unknown01[3];
	long time4;
	bool flag8;
};

extern s_light_globals *g_light_globals;
void ai_vehicle_driver_changed(long vehicle_index);
long havok_component_new(long object_index);
void havok_component_delete(long component_index);
void havok_component_build_for_object(long component_index);
void havok_component_add_to_world(s_havok_component *component);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
bool havok_component_find_clear_position(point3f *arg_0, s_havok_component *component, long rigid_body_index, long type, point3f const *target,
	vector3f const *offset, s_location *location, real a5, real radius, bool a7, point3f const *root_point,
	long root_index);
void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);
long object_get_controlling_parent(long object_index);
bool collision_move_point_until_blocked(point3f const *from, point3f const *to, long ignore_object_index, long ignore_unit_index,
	point3f *result);
bool animation_can_request_mode(void *data, long mode);
bool ai_unit_is_friendly_player(long unit_index, long actor_index, bool notify);
bool __stdcall vehicle_seat_can_take_unit(long unit_index, long vehicle_index, short seat_index, long *a, bool *b);
bool game_is_team_hostile(short team_a, short team_b);
bool game_is_distributed_client();
void *actor_get_current_weapon_settings(long actor_index);
long unit_inventory_weapon_index(long unit_index, short weapon_index);
struct s_collision_test_result;
bool collision_trace_between_points(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long ignore_unit_index, s_collision_test_result *result);
s_location *object_get_root_location(long object_index, s_location *location);
long __stdcall damage_apply_in_radius(s_damage_event *data, long ignore_object_index);
short *object_resolve_damage_material(long object_index, short *material_type);
struct s_globals_element;
class c_surface_material_index;
s_globals_element *global_material_get_by_index(c_surface_material_index index);
bool weapon_prevents_driver_seat(long weapon_index);
bool weapon_prevents_gunner_seat(long weapon_index);
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector, long ignore_object_index,
	long ignore_unit_index, s_collision_test_result *result);
bool object_memory_append(long object_index, long block_offset, short size, long a);
void __stdcall unit_animation_reset(long unit_index);
void unit_dialogue_choose_definition(long unit_index, long a);
bool __stdcall unit_get_weapon_pickup_options(long unit_index, long weapon_index, bool *modes);
void simulation_event_send_pickup_weapon(long unit_index, long definition_index);
real normalize2d(point2f *v);
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);
/* a unit action state, returned by value through the caller's temporary */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state unit_action_get_pose_mode(long unit_index);
bool unit_animation_play_hit_reaction(long unit_index, long type, short side, short value, bool *flag, short *side_out, short *value_out);
void object_blend_node_orientations(long object_index, real seconds);
bool weapon_cannot_be_put_away(long weapon_index);
real unit_animation_get_event_time(long object_index);
real unit_animation_get_elapsed_time(long object_index, real *duration);
bool simulation_object_is_client_copy(long object_index);
void __stdcall damage_destroy_object(long object_index);
void unit_action_set_horizontal_facing(long unit_index, point2f const *facing);
void __stdcall biped_on_death(long arg_159e6d_2, long object_index, point3f const *point, bool knocked);
void player_set_unit(long player_index, long unit_index);
void players_update_dead_flags(void);
void actor_remove_and_adjust_drops(long actor_index);
void unit_end_active_camouflage(long unit_index, real rate);
void unit_dialogue_stop(long unit_index);
/* the weapon's control flags from its holder: a word, passed by value */
struct s_weapon_control_flags
{
	word bits;
};
void weapon_set_control_input(long weapon_index, s_weapon_control_flags value, real amount);
bool weapon_has_infinite_ammunition(long weapon_index);
long weapon_get_reserve_rounds(long magazine_index, long weapon_index, bool weapon_only);
bool game_engine_player_has_infinite_ammunition(long player_index);
bool game_engine_is_active(void);
bool weapon_uses_heat(long weapon_index);
void player_restrict_weapon_pickup_options(long player_index, long weapon_index, bool *modes);
void weapon_request_animations(long weapon_index, long unit_index);
struct s_juggernaut_globals;
extern s_juggernaut_globals *g_juggernaut_globals;
long unit_animation_is_weapon_raised(long unit_index);
void unit_animation_raise_weapon(long unit_index, real time);
long unit_animation_is_weapon_lowered(long unit_index);
void unit_animation_lower_weapon(long unit_index, real time);
bool __stdcall unit_animation_blocks_new_action(long unit_index);
real vector3f_angle_between(vector3f const *a, vector3f const *b);
real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);
void vector3f_turn_with_acceleration(vector3f *forward, vector3f const *target, real rate, vector3f *position, real max_angle, real scale);
void object_request_late_update(long object_index);
long effect_start_at_object_position(long object_index, s_effect_owner const *owner, real scale_a, long tag_index, real scale_b,
	point3f const *origin, vector3f const *direction);
void game_engine_player_take_hit(long attacker_index, long player_index, bool flags);
bool unit_dialogue_react_to_damage(long unit_index, bool a, real b, real c, long definition_index, bool hard);
void unit_zoom_cancel(long unit_index, bool keep_weapon_zoom);
void ai_on_unit_killed(long unit_index, long attacker_index, short type, real amount);
void ai_on_unit_damage_impulse(long unit_index, real shake, vector3f const *direction);
void unit_turn_direction_within_limits(transform4x3f const *frame, vector3f *current, vector3f const *desired, real rate, vector3f *velocity,
	real const *limits, real arg_3097c5_2, real pitch_rate);
bool __stdcall unit_animation_base_change(long unit_index, long mode, long weapon_class, long weapon_type, long set, real blend,
	bool force, long flags);
bool weapon_is_melee_weapon(long weapon_index);
long object_get_root(long object_index);
struct s_location;
#include "impacts.h"
void material_effects_play(long tag_index, long object_index, long index, long variant, c_surface_material_index material,
	point3f const *point, vector3f const *forward, long effect_value, s_location const *location, real scale);
long sound_play_on_node(long object_index, short value, point3f const *position, vector3f const *direction, real scale,
	long tag_index);


void damage_event_initialize(s_damage_event *data, long definition_index);
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14);

struct s_sound_label_play
{
	long label;
	long tag_index;
	real scale;
	char const *variant;
};

long sound_play_at_marker_position(long object_index, s_sound_label_play const *play, long marker_name);

/* sends the unit request 8 between two updates of the unit */
// @retail 0xc4820
void __stdcall unit_on_creation_finished(long unit_index)
{
	s_unit_request request;

	unit_create_starting_weapons(unit_index);
	memset(&request, 0, sizeof(request));
	request.type = 8;
	unit_request_dispatch(unit_index, &request);
	vehicle_update_driver_and_gunner(unit_index);
}

/* whether nothing holds the unit back: false when +0x13c is set and the
   unit has no parent, or is in a third-person seat of it */
// @retail 0xc4970
bool unit_aim_limits_apply(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = true;

	if (unit->player_index != NONE && (unit->parent_index == NONE || unit_rides_third_person_seat(unit_index)))
	{
		result = false;
	}
	return result;
}

/* plays one of the globals' sounds at the object's marker 0x4000095 */
// The last two instructions to match were the marker immediate (eax) and the play record's address (edi):
// callers set up register arguments last to first, so sound_play_at_marker_position takes the play record before the marker name.
// @retail 0xc5890
void unit_play_toggle_sound(long object_index, short index)
{
	long tag_index = *(long *)(*(byte **)((byte *)g_globals_tag + 0x134) + index * 8 + 0xe8);

	if (tag_index != NONE)
	{
		s_sound_label_play play;

		play.label = NONE;
		play.tag_index = tag_index;
		play.scale = 1.0f;
		play.variant = 0;
		sound_play_at_marker_position(object_index, &play, 0x4000095);
	}
}

/* the unit's per-tick checks: whether any of them changed something */
// @retail 0xc6b30
bool __stdcall unit_on_update(long unit_index)
{
	bool changed = unit_update_control_input(unit_index);

	changed |= unit_update_weapon_control(unit_index);
	changed |= unit_update_aim_and_look(unit_index);
	changed |= unit_fade_rider_presence(unit_index);
	changed |= unit_update_damage_timers(unit_index);
	unit_dialogue_spoken_line_advance(unit_index);
	unit_update_team(unit_index);
	unit_camouflage_update(unit_index);
	unit_update_light_toggle(unit_index);
	return changed;
}

// Makes the unit hold the given buttons down for a number of ticks.
// @retail 0xc6f80
void __stdcall unit_force_buttons_for_ticks(long unit_index, long a, long b)
{
	s_unit *unit = UNIT_GET(unit_index);

	unit->forced_button_ticks = a;
	unit->forced_buttons = b;
}

/* whether the unit's animation is one of three (or unit_animation_is_seat_entry holds) */
// @retail 0xc70b0
bool unit_animation_is_changing_seat(long unit_index)
{
	bool result = unit_animation_is_seat_entry(unit_index);

	if (!result)
	{
		long name = UNIT_ANIMATION(UNIT_GET(unit_index))->name;

		if (name == 0x80000c4 || name == 0x400004a || name == 0x50000c3)
		{
			result = true;
		}
	}
	return result;
}

/* the last object of the chain the units' +0x24c links. The link is tested
   through the unit and the result read through the pointer, as retail reloads it */
// @retail 0xc7100
long unit_get_last_gunner(long unit_index)
{
	long result = NONE;
	s_unit *unit = UNIT_GET(unit_index);
	long *next = &unit->gunner_index;
	long value = *next;

	while (value != NONE)
	{
		result = *next;
		unit = UNIT_GET(result);
		value = unit->gunner_index;
		next = &unit->gunner_index;
	}
	return result;
}

// Gets the zoom level the unit uses now, or -1.
// @retail 0xc8860
short unit_current_magnification_step(long unit_index)
{
	return UNIT_GET(unit_index)->current_magnification_step;
}

/* whether the unit, a biped, has bit 4 of +0x348 set */
// @retail 0xc8a10
bool unit_is_sprinting(long unit_index)
{
	bool result = false;
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->type == 0)
	{
		result = (unit->biped_flags >> 4) & 1;
	}
	return result;
}

/* the number of seats unit_collect_seats lists for the object */
// @retail 0xc8b80
short __stdcall unit_get_seat_list(long object_index, s_object_seat *seats, short maximum_count)
{
	short count = 0;

	unit_collect_seats(object_index, seats, &count, maximum_count);
	return count;
}

/* clears the unit's flag 2 at +0x10a and its state that depends on it */
// @retail 0xcaf00
void unit_revive(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	unit->vitality_flags &= ~4;
	object_refresh_cluster_record(unit_index);
	object_list_update(unit_index, false, NONE);
	object_restore_damage_state(unit_index);
	word_flags_set((word *)((byte *)unit + unit->animation_control_offset), 2, false);
	if ((1 << unit->type) & 1)
	{
		biped_on_reanimation(unit_index);
	}
}

/* the position of the unit's marker 0x4000095 */
// @retail 0xcaf60
void unit_locate_head(long unit_index, point3f *position)
{
	s_object_marker marker;

	object_find_markers(unit_index, 0x4000095, &marker, 1, false);
	*position = marker.matrix.position;
}

/* the position of the unit's marker 0x40000bd */
// @retail 0xcaf90
void unit_get_body_marker_position(long unit_index, point3f *position)
{
	s_object_marker marker;

	object_find_markers(unit_index, 0x40000bd, &marker, 1, false);
	*position = marker.matrix.position;
}

// Gets the direction the unit aims in.
// @retail 0xcb7e0
void unit_get_aim_direction(long unit_index, vector3f *vector)
{
	*vector = UNIT_GET(unit_index)->aim_direction;
}

/* the first weapon the unit holds that is neither its current nor its next */
// @retail 0xcbe60
long unit_find_unused_weapon(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	long result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (i != unit->current_weapon_index && i != unit->next_weapon_index && unit->weapon_object_indices[i] != NONE)
		{
			result = unit->weapon_object_indices[i];
			break;
		}
	}
	return result;
}

/* whether the unit (or what +0x248 names) has an actor */
// @retail 0xcc380
bool unit_is_controlled_by_actor(long object_index)
{
	s_unit *unit = UNIT_GET(object_index);

	if (unit->driver_index != NONE)
	{
		unit = UNIT_GET(unit->driver_index);
	}
	return unit->actor_index != NONE;
}

/* the name of the unit's current animation, or NONE when it has none */
inline long unit_animation_name(long unit_index)
{
	long result = NONE;
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_animation *animation = UNIT_ANIMATION(unit);

	if (animation->graph_tag_index != NONE && animation->channel_graph_tag_index != NONE && animation->channel_animation_index != NONE)
	{
		result = animation->name;
	}
	return result;
}

/* whether the unit's animation is 0x600008c */
// @retail 0xcc3c0
bool unit_is_playing_hard_flinch(long unit_index)
{
	bool result = false;

	if (unit_animation_name(unit_index) == 0x600008c)
	{
		result = true;
	}
	return result;
}

/* whether the unit's animation is 0xd000042 or 0xc000043 */
// @retail 0xcc410
bool unit_is_playing_death_animation(long unit_index)
{
	long name = unit_animation_name(unit_index);

	return name == 0xd000042 || name == 0xc000043;
}

/* whether the unit's seat has bit 2 of its flags */
// @retail 0xcc750
bool unit_seat_steers(long unit_index, short seat_index)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	bool result = false;

	if (seat_index >= 0 && seat_index < UNIT_SEAT_COUNT(definition))
	{
		result = UNIT_SEATS(definition)[seat_index].flags.can_steer;
	}
	return result;
}

/* whether the unit's seat has bit 3 of its flags */
// @retail 0xcc7b0
bool unit_seat_controls_weapon(long unit_index, short seat_index)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	bool result = false;

	if (seat_index >= 0 && seat_index < UNIT_SEAT_COUNT(definition))
	{
		result = UNIT_SEATS(definition)[seat_index].flags.controls_weapon;
	}
	return result;
}

// Gets the equipment the unit carries, or -1.
// @retail 0xccb80
long unit_carried_item_index(long unit_index)
{
	return UNIT_GET(unit_index)->equipment_index;
}

/* adds to the unit's count of a grenade type and makes it current */
// @retail 0xcccd0
short unit_give_grenades(long unit_index, short grenade_type, short delta)
{
	s_unit *unit = UNIT_GET(unit_index);

	unit->grenade_counts[grenade_type] += delta;
	s_unit *again = UNIT_GET(unit_index);
	again->next_grenade_index = (char)grenade_type;
	again->current_grenade_index = (char)grenade_type;
	return unit->grenade_counts[grenade_type];
}

/* the unit's first empty weapon slot, or NONE */
// @retail 0xcd620
short unit_find_empty_weapon_slot(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	short result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (unit->weapon_object_indices[i] == NONE)
		{
			result = (short)i;
			break;
		}
	}
	return result;
}

/* the unit's count of a grenade type */
// @retail 0xcdff0
short unit_grenades_left_of_type(long unit_index, short grenade_type)
{
	if (grenade_type != NONE)
	{
		return UNIT_GET(unit_index)->grenade_counts[grenade_type];
	}
	return 0;
}

// Gets the type of grenade the unit would throw, or -1.
// @retail 0xce020
short unit_get_selected_grenade_type(long unit_index)
{
	return UNIT_GET(unit_index)->current_grenade_index;
}

/* runs unit_remove_weapon_from_slot on each weapon slot but the current and the next */
// @retail 0xcece0
void unit_drop_holstered_weapons(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	for (long i = 0; i < 4; i++)
	{
		if (i != unit->current_weapon_index && i != unit->next_weapon_index)
		{
			unit_remove_weapon_from_slot(unit_index, i, 0, false);
		}
	}
}

/* forgets the object +0x2a8 names when it is this one */
// @retail 0xceea0
void __stdcall unit_on_player_removed(long unit_index, long object_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->replicated_player_index == object_index)
	{
		unit->replicated_player_index = NONE;
	}
}

/* whether the unit is a biped that biped_is_airborne holds for */
// @retail 0xd03b0
bool unit_is_airborne(long unit_index)
{
	bool result = false;

	if (UNIT_GET(unit_index)->type == 0)
	{
		result = biped_is_airborne(unit_index);
	}
	return result;
}

/* starts listing the units among the object's children */
// @retail 0xd0590
void attached_unit_iterator_begin(long object_index, s_unit_child_iterator *iterator)
{
	s_unit *object = UNIT_GET(object_index);

	iterator->object_index = object_index;
	iterator->unit_index = NONE;
	iterator->seat_index = NONE;
	iterator->next_index = object->first_child_index;
}

/* the next unit among the object's children, or 0 */
// @retail 0xd05c0
s_damage_object *attached_unit_iterator_next(s_unit_child_iterator *iterator)
{
	s_damage_object *result = NULL;

	while (iterator->next_index != NONE)
	{
		long unit_index = iterator->next_index;
		s_unit *unit = UNIT_GET(unit_index);

		iterator->next_index = unit->next_sibling_index;
		if ((1 << unit->type) & 3)
		{
			iterator->unit_index = unit_index;
			iterator->seat_index = unit->parent_seat_index;
			result = (s_damage_object *)unit;
			break;
		}
	}
	return result;
}

/* clears the unit's weapon indices, then its weapons and +0x238 */
// @retail 0xc4880
void __stdcall unit_on_removal(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	unit->desired_primary_slot = NONE;
	unit->desired_secondary_slot = NONE;
	unit->current_weapon_index = NONE;
	unit->next_weapon_index = NONE;
	unit_empty_weapon_slots(unit_index);
	carried_equipment_delete(unit_index);
}

/* outside mode 4: steps the unit's 4-bit counter at +0x210 and marks the
   object +0xd4 names */
// @retail 0xcea00
void unit_weapon_set_advance(long unit_index)
{
	if (g_current_game_options->mode != 4)
	{
		s_unit *unit = unit_at_masked_index(unit_index);
		word counter = ((byte)unit->weapon_set_version + 1) & 0xf;

		if (counter == (word)NONE)
		{
			counter = 0;
		}
		unit->weapon_set_version = counter;
		unit->weapon_selection_version = counter;
		unit = unit_at_masked_index(unit_index);
		if (unit->replication_entity_index != NONE)
		{
			simulation_entity_mark_changed(unit->replication_entity_index, 0x2000);
		}
	}
}

/* the nearest seat unit_find_best_seat finds for the unit: its object and seat
   index; returns unit_find_best_seat's third result */
// @retail 0xc8ef0
short __stdcall unit_get_enterable_seat(long unit_index, long a, long *object_index, short *seat_index)
{
	short result = 0;
	long found_object_index = NONE;
	short found_seat_index = NONE;
	real distance = 3.4028235e38f;
	bool flag = false;

	unit_find_best_seat(unit_index, a, &found_object_index, &found_seat_index, &result, &distance, &flag);
	*object_index = found_object_index;
	*seat_index = found_seat_index;
	return result;
}

/* a number of ticks that shrinks with the difficulty: eight seconds' worth
   on easy and normal, six on heroic, four on legendary */
// @retail 0xc5340
short unit_camouflage_get_duration_ticks()
{
	real scale = 1.0f;
	long difficulty;

	if (g_current_game_options->state == 1)
	{
		difficulty = g_current_game_options->difficulty;
	}
	else
	{
		difficulty = 1;
	}
	switch ((short)difficulty)
	{
	case 2:
		scale = 0.75f;
		break;
	case 3:
		scale = 0.5f;
		break;
	}
	return (short)unit_round(g_game_time_globals->ticks_per_second * (scale * 8.0f));
}

/* the first of the unit's weapons whose definition has bit 3 at +0x12c */
// @retail 0xcfe40
short unit_find_unstowable_weapon_slot(long unit_index)
{
	short result = NONE;
	s_unit *unit = UNIT_GET(unit_index);

	for (long i = 0; i < 4; i++)
	{
		long weapon_index = unit->weapon_object_indices[i];

		if (weapon_index != NONE && TEST_FIELD_BIT((*(dword *)(UNIT_DEFINITION_GET(UNIT_GET(weapon_index)) + 0x12c) >> 3) & 1))
		{
			result = (short)i;
			break;
		}
	}
	return result;
}

/* the next grenade type the unit has, from the given one in a direction
   (0 keeps the given one when the unit has it) */
// @retail 0xcbec0
short unit_find_next_grenade_type(long unit_index, short grenade_type, short direction)
{
	s_unit *unit = UNIT_GET(unit_index);
	short result = NONE;

	if (grenade_type == NONE)
	{
		grenade_type = 0;
	}
	short type = grenade_type;
	do
	{
		if (unit->grenade_counts[type] > 0)
		{
			result = type;
			if (type != grenade_type || direction == 0)
			{
				break;
			}
		}
		if (direction < 0)
		{
			type = type == 0 ? 1 : type - 1;
		}
		else
		{
			type = type == 1 ? 0 : type + 1;
		}
	} while (type != grenade_type);
	return result;
}

/* whether the unit rides in a seat of its parent unit with bit 6 */
// @retail 0xc48f0
bool unit_rides_third_person_seat(long unit_index)
{
	bool result = false;

	if (unit_index != NONE)
	{
		s_unit *unit = UNIT_GET(unit_index);

		if (unit->parent_index != NONE)
		{
			s_unit *parent = UNIT_GET(unit->parent_index);

			if ((1 << parent->type) & 3)
			{
				result = (*(dword *)&UNIT_SEATS(UNIT_DEFINITION_GET(parent))[unit->parent_seat_index].flags >> 6) & 1;
			}
		}
	}
	return result;
}

/* stores the position unit_get_acceleration_frame finds for the unit at +0x270 and clears the
   vector at +0x27c */
// @retail 0xd1000
void unit_reset_ride_acceleration(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_camera_data camera;
	transform4x3f matrix;

	if (unit_get_acceleration_frame(unit_index, &matrix, &camera))
	{
		real_point3d_set(&unit->previous_ride_position, matrix.position.x, matrix.position.y, matrix.position.z);
	}
	unit->previous_ride_velocity.i = 0.0f;
	unit->previous_ride_velocity.j = 0.0f;
	unit->previous_ride_velocity.k = 0.0f;
}

/* how far the unit's animation 0x700005c (rising) or 0x700005d (falling)
   has run, as 0 to 1; 1 otherwise */
// @retail 0xd1410
real vehicle_get_open_fraction(long unit_index)
{
	real result = 1.0f;

	if (unit_index != NONE)
	{
		s_unit_animation *animation = UNIT_ANIMATION(UNIT_GET(unit_index));

		if (animation->name == 0x700005c)
		{
			result = 0.0f;
			if (animation->channel_graph_tag_index != NONE && animation->channel_animation_index != NONE)
			{
				result = ((c_animation_channel *)animation)->get_frame_ratio();
			}
		}
		else if (animation->name == 0x700005d)
		{
			real ratio = 0.0f;

			if (animation->channel_graph_tag_index != NONE && animation->channel_animation_index != NONE)
			{
				ratio = ((c_animation_channel *)animation)->get_frame_ratio();
			}
			result = 1.0f - ratio;
		}
	}
	return result;
}

/* the definition of the seat the unit rides in, or 0 */
// @retail 0xc8fc0
s_unit_seat_definition *unit_get_seat_definition(long unit_index)
{
	s_unit_seat_definition *result = 0;
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->parent_index != NONE)
	{
		short seat_index = unit->parent_seat_index;

		if (seat_index != NONE)
		{
			s_unit *parent = UNIT_GET(unit->parent_index);

			if ((1 << parent->type) & 3)
			{
				result = &UNIT_SEATS(UNIT_DEFINITION_GET(parent))[seat_index];
			}
		}
	}
	return result;
}

/* stops five of the unit's request types, sends request 0x13 and runs
   unit_animation_stop_overlays */
// @retail 0xce040
void unit_free_hands_for_seat(long unit_index)
{
	s_unit_request request;

	unit_action_interrupt(unit_index, 8);
	unit_action_interrupt(unit_index, 0x12);
	unit_action_interrupt(unit_index, 0);
	unit_action_interrupt(unit_index, 0xa);
	unit_action_interrupt(unit_index, 0x1b);
	memset(&request, 0, sizeof(request));
	request.type = 0x13;
	unit_request_dispatch(unit_index, &request);
	unit_animation_stop_overlays(unit_index);
}

/* a unit state set to its defaults: the name 0x6000086, NONE indices and
   the default vector three times */
struct s_unit_control_input
{
	long name;
	short aiming_mode;
	short weapon_set_identifier;
	char main_hand_slot;
	char offhand_slot;
	short grenade_index;
	short magnification_step;
	byte unknown0e[2];
	long input_bits;
	vector3f throttle;
	long main_fire_pull;
	long offhand_fire_pull;
	vector3f desired_heading;
	vector3f target_direction;
	vector3f head_direction;
	vector3f eye_target_point;
	s_unit_state_tail tail;
};

// Fills a control state with neutral values: no buttons, no weapon choice and default directions.
// @retail 0xc6ef0
void unit_control_state_set_defaults(s_unit_control_input *state)
{
	memset(state, 0, sizeof(*state));
	state->aiming_mode = 0;
	state->name = 0x6000086;
	state->weapon_set_identifier = NONE;
	state->main_hand_slot = NONE;
	state->offhand_slot = NONE;
	state->grenade_index = NONE;
	state->magnification_step = NONE;
	state->desired_heading = *g_real_math_forward3d;
	state->target_direction = *g_real_math_forward3d;
	state->head_direction = *g_real_math_forward3d;
	unit_state_tail_clear(&state->tail);
}

/* how far the unit's timer at +0x2be has run, by its kind at +0x2bc: kind 1
   counts down from 0xc5340's ticks, kind 2 up to ten seconds */
// @retail 0xc53c0
real unit_camouflage_get_spent_fraction(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	switch (unit->camouflage_state)
	{
	case 1:
		return 1.0f - (real)unit->camouflage_ticks / (real)unit_camouflage_get_duration_ticks();
	case 2:
		return (real)unit->camouflage_ticks / (real)unit_round(g_game_time_globals->ticks_per_second * 10.0f);
	}
	return 0.0f;
}

/* in mode 4, tells the player and actor code when the unit's +0x13c and
   +0x130 no longer match the ones it last saw (+0x2a8, +0x2ac) */
// @retail 0xd0d20
void unit_follow_network_controller(long unit_index)
{
	if (g_current_game_options->mode == 4)
	{
		s_unit *unit = UNIT_GET(unit_index);

		if (unit->player_index != unit->replicated_player_index)
		{
			if (unit->player_index != NONE)
			{
				simulation_unit_remove_player(unit_index);
			}
			long player_index = unit->replicated_player_index;
			if (player_index != NONE && record_pool_lookup(g_player_records, player_index))
			{
				simulation_unit_set_player(unit_index, player_index);
			}
		}
		if (unit->actor_slot_index != unit->replicated_actor_index)
		{
			if (unit->actor_slot_index != NONE)
			{
				simulation_unit_release_actor_slot(unit_index);
			}
			if (unit->replicated_actor_index != NONE)
			{
				simulation_unit_assign_actor_slot(unit_index, unit->replicated_actor_index);
			}
		}
	}
}

/* sends request 0x13 when the unit holds two weapons and either of them
   fails weapon_can_dual_wield; each weapon is read through its own copy of the object
   pool, so the guard and both reads look the unit up again, as retail does */
// @retail 0xd1540
void __stdcall unit_drop_unpaired_second_weapon(long unit_index)
{
	if (UNIT_GET(unit_index)->current_weapon_index != NONE && UNIT_GET(unit_index)->next_weapon_index != NONE)
	{
		s_record_pool *objects = g_object_headers;
		s_record_pool *other_objects = g_object_headers;

		short index = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit->current_weapon_index;
		long weapon_index = NONE;

		if (index != NONE)
		{
			weapon_index = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit->weapon_object_indices[index];
		}
		short other_index = ((s_unit_header *)other_objects->data)[unit_index & 0xffff].unit->next_weapon_index;
		long other_weapon_index = NONE;

		if (other_index != NONE)
		{
			other_weapon_index = ((s_unit_header *)other_objects->data)[unit_index & 0xffff].unit->weapon_object_indices[other_index];
		}

		if (!weapon_can_dual_wield(weapon_index) || !weapon_can_dual_wield(other_weapon_index))
		{
			unit_request_by_type(unit_index, 0x13);
		}
	}
}

/* a weapon the unit starts with: its tag and rounds */
struct s_unit_starting_weapon
{
	byte unknown00[4];
	long tag_index;
	short rounds_loaded;
	word rounds_total;
};

/* creates a starting weapon for the unit; when asked, sets bit 8 of the
   weapon's item flags (the word at +0x12c) */
// @retail 0xccd60
long unit_create_profile_weapon(s_unit_starting_weapon const *weapon, long unit_index, bool flag)
{
	long object_index = NONE;

	if (weapon->tag_index != NONE)
	{
		byte data[0xc4];

		object_placement_set_defaults(data, weapon->tag_index, unit_index, 0);
		object_index = object_new_from_placement(data);
		if (object_index != NONE)
		{
			s_unit *object = UNIT_GET(object_index);

			if (*(long *)(UNIT_DEFINITION_GET(object) + 0x2c0) > 0)
			{
				weapon_magazine_set_rounds(object_index, weapon->rounds_loaded, 0, weapon->rounds_total);
			}
			if (flag)
			{
				*(word *)((byte *)object + 0x12c) |= 0x100;
			}
		}
	}
	return object_index;
}

/* whether either weapon the unit holds is in state 1 or 2 (+0x20c) */
// @retail 0xcc0c0
bool unit_is_charging_weapon(long unit_index)
{
	s_record_pool *objects = g_object_headers;
	bool result = false;

	for (long hand = 0; hand < 2; hand++)
	{
		s_unit *holder = UNIT_GET(unit_index);
		short index = (&holder->current_weapon_index)[hand];
		long weapon_index = index != NONE ? holder->weapon_object_indices[index] : NONE;

		if (weapon_index != NONE)
		{
			char *weapon;

			result = result ||
				(weapon = (char *)((s_unit_header *)objects->data)[weapon_index & 0xffff].unit)[0x20c] == 1 ||
				weapon[0x20c] == 2;
		}
	}
	return result;
}

/* gets rid of an object the unit held: deletes it (mode 1, or when the
   unit or the object's definition asks) or has unit_toss_object drop it with an
   animation by mode */
// @retail 0xce470
void unit_discard_object(long unit_index, long object_index, long mode)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(object_index));

	if (TEST_FIELD_BIT((UNIT_GET(unit_index)->state_flags >> 16) & 1))
	{
		mode = 1;
	}
	if (*(long *)(definition + 0x38) == NONE)
	{
		mode = 1;
	}
	item_take_out_of_inventory(object_index);
	item_set_owner_unit(object_index, NONE);
	if (mode == 1)
	{
		object_request_deletion(object_index);
	}
	else
	{
		long name = 0;

		switch (mode)
		{
		case 2:
			name = 0xa0005ad;
			break;
		case 3:
			name = 0x9000536;
			break;
		}
		unit_toss_object(unit_index, name, object_index, 1.0f);
	}
}

/* the unit's next zoom level after the given one: its weapon's (weapon_get_next_zoom_level)
   when the weapon has zoom levels (weapon_has_zoom), else, unless the weapon's
   flag 0 at +0x12e forbids it, the next of the globals' count (NONE past
   the last) */
// @retail 0xc8960
short unit_cycle_magnification(long unit_index, short value)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool flag = false;
	long weapon_index = unit_inventory_weapon_index(unit_index, unit->current_weapon_index);
	short result = NONE;

	if (weapon_index != NONE)
	{
		byte *definition = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));

		flag = *(definition + 0x12e) & 1;
		if (weapon_has_zoom(weapon_index))
		{
			result = weapon_get_next_zoom_level(weapon_index, value);
			goto done;
		}
	}
	if (!flag)
	{
		long count = *(long *)(*(byte **)((byte *)g_globals_tag + 0x134) + 0xb8);

		if (count > 0 && value + 1 < count)
		{
			result = value + 1;
		}
	}
done:
	return result;
}

/* sends request 0x17 when the unit's seat has bit 15 */
// @retail 0xd12b0
void vehicle_seat_request_opening(long unit_index, long seat_index, bool a, bool b)
{
	if (unit_index != NONE && seat_index != NONE &&
		TEST_FIELD_BIT((*(dword *)&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit_index)))[seat_index].flags >> 15) & 1))
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x17;
		request.playback_options.animation_variant = a;
		request.playback_options.should_hold_animation = b;
		unit_request_dispatch(unit_index, &request);
	}
}

/* sends request 0x18 when the unit's seat has bit 15 */
// @retail 0xd1360
void __stdcall vehicle_seat_request_closing(long unit_index, long seat_index, bool a, bool b)
{
	if (unit_index != NONE && seat_index != NONE &&
		TEST_FIELD_BIT((*(dword *)&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit_index)))[seat_index].flags >> 15) & 1))
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x18;
		request.playback_options.animation_variant = a;
		request.playback_options.should_hold_animation = b;
		unit_request_dispatch(unit_index, &request);
	}
}

/* the dot product of two vectors' horizontal (i, j) parts */
static inline real unit_dot_product2d(vector3f const *a, vector3f const *b)
{
	return a->i * b->i + a->j * b->j;
}

/* whether a biped faces along the direction: always while in animation
   0x6000084, else by the sign of its facing's dot product with it */
// @retail 0xcc010
bool __stdcall unit_is_facing_along_direction(long object_index, vector3f const *direction)
{
	s_unit *unit = (s_unit *)object_try_get(object_index, 3);
	bool result = false;

	if (unit && unit->type == 0)
	{
		long unknown;
		long name = NONE;

		unit_animation_get_current_names(object_index, &name, &unknown);
		if (!(*(UNIT_DEFINITION_GET(unit) + 0xbe) & 1))
		{
			if (name == 0x6000084)
			{
				result = true;
			}
			else
			{
				result = unit_dot_product2d((vector3f const *)&unit->look_direction, direction) > 0.0f;
			}
		}
	}
	return result;
}

/* the byte at +0x10a as bits */
struct s_unit_flags_10a_view
{
	word bit0 : 1;
	word bit1 : 1;
	word body_depleted : 1;
	word unknown3 : 4;
	word is_invulnerable : 1;
};

/* the unit's death outside mode 4: clears its flags, applies the globals'
   damage at +0x144 to it and, unless flag 2 at +0x10a, marks it */
// @retail 0xcffc0
void unit_die_when_timer_expires(long unit_index)
{
	if (g_current_game_options->mode != 4)
	{
		s_unit *unit = UNIT_GET(unit_index);
		byte *globals = *(byte **)((byte *)g_globals_tag + 0x144);

		bit_vector_set(&unit->state_flags, 21, false);
		bit_vector_set(&unit->state_flags, 5, false);
		((s_unit_flags_10a_view *)&unit->vitality_flags)->is_invulnerable = false;
		if (globals && *(long *)(globals + 0x48) != NONE)
		{
			s_damage_event damage;

			damage.material_index = NONE;
			damage_event_initialize(&damage, *(long *)(globals + 0x48));
			damage_apply_to_object(&damage, unit_index, NONE, NONE, NONE, 0);
		}
		if (!TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted))
		{
			unit->vitality_flags |= 0x20;
			object_wake_with_parents(unit_index);
		}
	}
}

/* whether vehicle_seat_accepts_approach holds for any of the seat's markers on the unit */
// @retail 0xc6fb0
bool __stdcall vehicle_seat_is_in_reach(long unit_index, long a, short seat_index)
{
	long marker_name = *(long *)((byte *)&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit_index)))[seat_index] + 0xc);
	bool found = false;
	s_object_marker markers[4];
	long count = object_find_markers(unit_index, marker_name, markers, 4, false);

	for (long i = 0; !found && i < count; i++)
	{
		if (vehicle_seat_accepts_approach(unit_index, a, seat_index, &markers[i].matrix.position, &markers[i].matrix.forward))
			found = true;
	}
	return found;
}

/* whether a rider of the unit sits in a seat with bit 11 whose +0x3e is
   the given value */
// @retail 0xc9200
bool __stdcall vehicle_seat_is_being_boarded(long unit_index, short value)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	bool result = false;
	s_object_child_iterator iterator;

	unit_rider_iterator_begin(&iterator, unit_index);
	while (unit_rider_iterator_next(&iterator) && !result)
	{
		if (iterator.child_value == unit_index && iterator.child_short != NONE)
		{
			s_unit_seat_definition *seat = &UNIT_SEATS(definition)[iterator.child_short];

			if (TEST_FIELD_BIT((*(dword *)&seat->flags >> 11) & 1) && *(short *)((byte *)seat + 0x3e) == value)
			{
				result = true;
			}
		}
	}
	return result;
}

/* how far out of range two values are for the unit: 0 within, 1 past the
   first limits, 2 past the second (its actor's, else its definition's) */
// @retail 0xc96b0
void unit_get_flinch_severity(long unit_index, long *result, real a, real b)
{
	s_unit *unit = UNIT_GET(unit_index);

	*result = 0;
	if (unit->actor_index != NONE)
	{
		byte *limits = (byte *)character_vitality_settings_get(*(long *)((byte *)g_actors->data + (unit->actor_index & 0xffff) * 0x888 + 0x54));

		if (limits)
		{
			if (a > *(real *)(limits + 0x24) || b > *(real *)(limits + 0x28))
			{
				*result = 2;
			}
			else if (a > *(real *)(limits + 0x18) || b > *(real *)(limits + 0x1c))
			{
				*result = 1;
			}
			return;
		}
	}
	byte *definition = UNIT_DEFINITION_GET(unit);
	if (b > *(real *)(definition + 0x10c))
	{
		*result = 2;
	}
	else if (b > *(real *)(definition + 0x104) || a > *(real *)(definition + 0x104))
	{
		*result = 1;
	}
}

/* puts a weapon in the unit's slot, or empties the slot and gets rid of
   the weapon there by mode (mode 4 keeps it) */
// @retail 0xcea70
void __stdcall unit_set_slot_weapon(short slot_index, long weapon_index, long mode, long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (weapon_index != NONE)
	{
		item_set_owner_unit(weapon_index, unit_index);
		item_put_in_inventory(weapon_index);
		unit->weapon_object_indices[slot_index] = weapon_index;
		unit->last_weapon_ready_time[slot_index] = 0;
	}
	else
	{
		long old_weapon_index = unit->weapon_object_indices[slot_index];

		unit->weapon_object_indices[slot_index] = NONE;
		if (mode != 4)
		{
			unit_discard_object(unit_index, old_weapon_index, mode);
		}
	}
	unit = UNIT_GET(unit_index);
	if (unit->replication_entity_index != NONE)
	{
		simulation_entity_mark_changed(unit->replication_entity_index, (1 << (slot_index + 0x12)) | (1 << (slot_index + 0xe)));
	}
	unit_weapon_set_advance(unit_index);
}

/* attaches the weapon to the unit at its hand's marker (the unit
   definition's +0x158 or +0x15c), at the unit's marker +0x160 when the
   weapon has it, else at the weapon definition's +0x284 */
// @retail 0xd0870
void __stdcall unit_attach_weapon_to_hand(long weapon_index, long unit_index, long secondary)
{
	byte *local_98b918_2 = UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	byte *weapon_tag_bytes = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
	long parent_marker_name;

	if (!secondary)
	{
		parent_marker_name = *(long *)(local_98b918_2 + 0x158);
	}
	else
	{
		parent_marker_name = *(long *)(local_98b918_2 + 0x15c);
	}
	s_object_marker marker;
	long marker_name = *(long *)(local_98b918_2 + 0x160);
	if (marker_name == NONE || marker_name == 0 ||
		!object_find_markers(weapon_index, marker_name, &marker, 1, true))
	{
		marker_name = *(long *)(weapon_tag_bytes + 0x284);
	}
	item_attach_to_unit_marker(weapon_index, unit_index, parent_marker_name, marker_name);
}

/* drops every weapon the unit holds (mode 1: deletes them) */
// @retail 0xccf20
void unit_empty_weapon_slots(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	for (long i = 0; i < 4; i++)
	{
		if (unit->weapon_object_indices[i] != NONE)
		{
			unit_set_slot_weapon((short)i, NONE, 1, unit_index);
		}
	}
}

/* counts down the unit's timers: +0x2e8 (clearing +0x2e4), +0x2ca (then
   runs ai_on_unit_damaged with +0x2c8..+0x2d0) and +0x1f4 (then unit_die_when_timer_expires); whether
   any ran */
// @retail 0xc6740
bool unit_update_damage_timers(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;

	if (unit->stun_ticks > 0)
	{
		if (--unit->stun_ticks == 0)
		{
			unit->stun_strength = 0.0f;
		}
		result = true;
	}
	if (unit->damage_report_delay_ticks > 0)
	{
		if (--unit->damage_report_delay_ticks == 0)
		{
			ai_on_unit_damaged(unit_index, unit->pending_attacker_index, unit->pending_damage_category, unit->peak_recent_damage, 0, true);
			unit->pending_damage_category = 0;
			unit->pending_attacker_index = NONE;
			unit->peak_recent_damage = 0.0f;
		}
		result = true;
	}
	if (unit->death_delay_ticks > 0)
	{
		if (--unit->death_delay_ticks == 0)
		{
			unit_die_when_timer_expires(unit_index);
		}
		return true;
	}
	return result;
}

/* one of a unit definition's weapons (+0x1c4, 8 bytes each) */
struct s_unit_definition_weapon
{
	long unknown0;
	long tag_index;
};

/* creates the unit definition's starting weapons (+0x1c0, +0x1c4) and
   gives them to the unit; deletes those it cannot take (or, in state 2,
   already has) */
// @retail 0xccab0
void unit_create_starting_weapons(long unit_index)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(unit_index));

	for (long i = 0; i < *(long *)(definition + 0x1c0); i++)
	{
		s_unit_definition_weapon *entry = &(*(s_unit_definition_weapon **)(definition + 0x1c4))[i];

		if (entry->tag_index != NONE)
		{
			byte data[0xc4];

			object_placement_set_defaults(data, entry->tag_index, unit_index, 0);
			long weapon_index = object_new_from_placement(data);
			if (weapon_index != NONE)
			{
				if ((g_current_game_options->state == 2 &&
					unit_has_weapon_definition(unit_index, UNIT_GET(weapon_index)->definition_index)) ||
					!unit_give_weapon(unit_index, weapon_index, 1))
				{
					object_request_deletion(weapon_index);
				}
			}
		}
	}
}

/* lowers both of the unit's weapons (requests 8 and 0x12), then drops them */
// @retail 0xccff0
void __stdcall unit_strip_weapons(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_request request;

	unit->desired_primary_slot = NONE;
	if (unit->current_weapon_index != NONE)
	{
		memset(&request, 0, sizeof(request));
		request.type = 8;
		request.playback_options.animation_variant = true;
		unit_request_dispatch(unit_index, &request);
	}
	unit->desired_secondary_slot = NONE;
	if (unit->next_weapon_index != NONE)
	{
		memset(&request, 0, sizeof(request));
		request.type = 0x12;
		request.playback_options.animation_variant = true;
		unit_request_dispatch(unit_index, &request);
	}
	unit_empty_weapon_slots(unit_index);
}

/* takes an amount from the unit's +0x2b0 and caps +0x2b8 (a quarter by
   default), unless its state +0x2bc is set (then unit_camouflage_switch runs) */
// @retail 0xd0e60
void unit_camouflage_weaken(long unit_index, real amount, real limit)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->camouflage_state)
	{
		unit_camouflage_switch(unit_index, 0);
		return;
	}
	if (limit == 0.0f)
	{
		limit = 0.25f;
	}
	if (limit > unit->camouflage_fade_rate)
	{
		limit = unit->camouflage_fade_rate;
	}
	unit->camouflage_fade_rate = limit;
	unit->camouflage_strength -= amount;
	if (TEST_FIELD_BIT((unit->state_flags >> 3) & 1) && 0.05f > unit->camouflage_strength)
	{
		unit->camouflage_strength = 0.05f;
	}
	s_unit *current = UNIT_GET(unit_index);

	if (current->replication_entity_index != NONE)
	{
		simulation_entity_mark_changed(current->replication_entity_index, 0x800000);
	}
}

/* which hands the unit holds weapons in, and whether its seat lacks bit 5 */
struct s_unit_weapon_hands
{
	byte unknown00[8];
	bool one;
	bool two;
	bool seat_allows;
	byte unknown0b;
};

// Tells whether the unit holds one weapon or two, and whether its seat lets it use them.
// @retail 0xcb430
void unit_describe_held_weapons(long unit_index, s_unit_weapon_hands *hands)
{
	s_record_pool *objects = g_object_headers;
	s_unit *unit = UNIT_GET(unit_index);

	memset(hands, 0, sizeof(*hands));
	if (unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->current_weapon_index) != NONE)
	{
		s_unit *next = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit;
		short next_index = next->next_weapon_index;

		if (next_index != NONE && next->weapon_object_indices[next_index] != NONE)
		{
			hands->two = true;
		}
		else
		{
			hands->one = true;
		}
	}
	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit *parent = ((s_unit_header *)objects->data)[unit->parent_index & 0xffff].unit;

		hands->seat_allows = !((*(dword *)&UNIT_SEATS(UNIT_DEFINITION_GET(parent))[unit->parent_seat_index].flags >> 5) & 1);
	}
}

/* asks the unit sharing the seat group of the unit's seat to get out
   (request 0x20); returns false */
// @retail 0xd0f30
bool __stdcall unit_eject_boarded_occupant(long unit_index, bool a, bool b)
{
	s_unit *unit = UNIT_GET(unit_index);
	long parent_index = unit->parent_index;
	if (parent_index == NONE)
		return false;
	s_unit *parent = UNIT_GET(parent_index);
	if (!((1 << parent->type) & 3))
		return false;
	short seat_index = unit->parent_seat_index;
	if (seat_index == NONE)
		return false;
	s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(parent))[seat_index];
	long occupant_index = NONE;
	if (*(short *)((byte *)seat + 0x3e) != NONE)
		occupant_index = unit_seat_find_seated_child(parent_index, *(short *)((byte *)seat + 0x3e));
	if (occupant_index != NONE && occupant_index != unit_index)
	{
		s_unit_request request;
		request.type = 0x20;
		request.playback_options.animation_variant = a;
		request.playback_options.should_hold_animation = b;
		if (unit_request_dispatch(occupant_index, &request))
			vehicle_update_driver_and_gunner(parent_index);
	}
	return false;
}

/* lowers the weapon in one of the unit's hands (request 8, or 0x12 for the
   second hand) */
// @retail 0xcd4e0
bool __stdcall unit_put_away_hand_weapon(long unit_index, short hand, bool flag)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;

	if ((&unit->current_weapon_index)[hand] != NONE && (&unit->desired_primary_slot)[hand] != NONE)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		(&unit->desired_primary_slot)[hand] = NONE;
		request.type = hand != 0 ? 0x12 : 8;
		request.playback_options.animation_variant = flag;
		if (unit_request_dispatch(unit_index, &request))
		{
			if (hand)
			{
				unit_weapon_set_advance(unit_index);
			}
			if (unit->player_index != NONE)
			{
				player_reset_weapon_selection(unit->player_index);
			}
			result = true;
		}
	}
	return result;
}

/* the weapon the unit, or the first rider down its children with bit 27 of
   its definition's +0xbc, holds; which unit holds it */
// @retail 0xcbd80
long __stdcall unit_find_usable_weapon(long object_index, long *holder_index)
{
	s_record_pool *objects = g_object_headers;
	long weapon_index = unit_inventory_weapon_index(object_index, UNIT_GET(object_index)->current_weapon_index);

	if (weapon_index != NONE)
	{
		if (holder_index)
		{
			*holder_index = object_index;
		}
	}
	else
	{
		for (long child_index = ((s_unit_header *)objects->data)[object_index & 0xffff].unit->first_child_index; child_index != NONE;)
		{
			s_unit *child = UNIT_GET(child_index);

			if ((1 << child->type) & 3 && TEST_FIELD_BIT((*(dword *)(UNIT_DEFINITION_GET(child) + 0xbc) >> 27) & 1))
			{
				weapon_index = unit_find_usable_weapon(child_index, holder_index);
				if (weapon_index != NONE)
				{
					break;
				}
			}
			child_index = child->next_sibling_index;
		}
	}
	return weapon_index;
}

/* empties a weapon slot of the unit (deleting the weapon in mode 4, when
   it is used up, or in state 2 when it is neither kept nor fit), and
   resets the hands that would have taken it */
// @retail 0xce920
void unit_remove_weapon_from_slot(long unit_index, long slot_index, long mode, bool flag)
{
	s_unit *unit = UNIT_GET(unit_index);
	long weapon_index = unit->weapon_object_indices[(short)slot_index];

	if (weapon_index != NONE)
	{
		if (g_current_game_options->mode == 4 || *(real *)((byte *)UNIT_GET(weapon_index) + 0x184) >= 1.0f ||
			(g_current_game_options->state == 2 && !weapon_has_ammunition(weapon_index) && !weapon_can_dual_wield(weapon_index)))
		{
			mode = 1;
		}
		unit_set_slot_weapon((short)slot_index, NONE, mode, unit_index);
		for (long hand = 0; hand < 2; hand++)
		{
			if ((short)slot_index == (&unit->desired_primary_slot)[hand])
			{
				if (flag)
				{
					(&unit->desired_primary_slot)[hand] = (char)unit_find_next_weapon_slot(unit_index, NONE, (&unit->current_weapon_index)[hand], 0);
				}
				else
				{
					(&unit->desired_primary_slot)[hand] = NONE;
				}
			}
		}
	}
}

/* once: sets the unit's flag 21 and a random angle at +0x2d8 around its
   actor's direction (or its own facing) */
// @retail 0xcfec0
void unit_begin_wandering(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (!TEST_FIELD_BIT((unit->state_flags >> 21) & 1))
	{
#if GAME_BUILD
		// unit_begin_wandering writes three numbers; the third would land on whatever a compiler puts behind two.
		real actor_vector[3];
#else
		real actor_vector[2];
#endif
		real range;

		bit_vector_set(&unit->state_flags, 21, true);
		if (unit->actor_index != NONE && actor_get_movement_direction(unit->actor_index, actor_vector))
		{
			unit->wander_angle = 0.0f;
			range = 0.43633232f;
		}
		else
		{
			/* the angle keeps the vector's first component, as in retail; the
			   named double gives retail's 8-byte aligned frame */
			double angle = atan2(unit->forward.j, unit->forward.i);
			actor_vector[0] = (real)angle;

			if (actor_vector[0] > 3.1415927f)
			{
				actor_vector[0] -= 6.2831855f;
			}
			unit->wander_angle = actor_vector[0];
			range = 1.7453293f;
		}
		unit->wander_angle += random_real_between(&g_random_seeds->deterministic_seed, 0, 0, -range, range);
	}
}

/* the object that answers for the unit: the vehicle when the unit's seat
   has bit 0 or 3, or a rider of that vehicle with bit 27 of its
   definition's +0xbc and its object flag 26; else the unit */
// @retail 0xcb6d0
long unit_get_aiming_object(long unit_index)
{
	if (unit_index != NONE)
	{
		s_unit *unit = UNIT_GET(unit_index);
		long parent_index = unit->parent_index;

		if (parent_index != NONE)
		{
			short seat_index = unit->parent_seat_index;

			if (seat_index != NONE)
			{
				s_unit *parent = UNIT_GET(parent_index);
				s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(parent))[seat_index];

				if (*(byte *)seat & 1 || TEST_FIELD_BIT((*(dword *)seat >> 3) & 1))
				{
					unit_index = parent_index;
				}
				for (long child_index = parent->first_child_index; child_index != NONE;
					child_index = UNIT_GET(child_index)->next_sibling_index)
				{
					s_unit *child = (s_unit *)object_try_get(child_index, 3);

					if (child && TEST_FIELD_BIT((*(dword *)(UNIT_DEFINITION_GET(child) + 0xbc) >> 27) & 1) &&
						TEST_FIELD_BIT((child->object_flags >> 26) & 1))
					{
						unit_index = child_index;
						break;
					}
				}
			}
		}
	}
	return unit_index;
}

/* applies a unit state (unit_control_state_set_defaults's) to the unit */
// @retail 0xc6de0
void unit_apply_control_state(long object_index, void *control)
{
	s_unit *unit = UNIT_GET(object_index);
	s_unit_control_input *state = (s_unit_control_input *)control;

	unit->throttle = state->throttle;
	unit->primary_trigger_pull = state->main_fire_pull;
	unit->secondary_trigger_pull = state->offhand_fire_pull;
	unit->aiming_mode = (char)state->aiming_mode;
	if (state->weapon_set_identifier == unit->weapon_selection_version)
	{
		*(dword *)&unit->weapon_selection_version = *(dword *)&state->weapon_set_identifier;
	}
	if (state->grenade_index != NONE)
	{
		unit->next_grenade_index = (char)state->grenade_index;
	}
	unit->desired_zoom_level = (char)state->magnification_step;
	unit->input_buttons = state->input_bits;
	unit->look_goal = state->head_direction;
	unit->aim_goal = state->target_direction;
	unit->facing_goal = state->desired_heading;
	unit->stance_name = state->name;
	unit->eye_target_point = state->eye_target_point;
	unit->aim_target = state->tail;
}

/* in mode 4: follows the unit's seat changes with requests: leaving the
   seat it last had (+0x2a0, +0x2a4) and, when it has no parent, going back
   to it (request 0x1c) */
// @retail 0xd0c10
void unit_follow_network_seat(long unit_index)
{
	if (g_current_game_options->mode == 4)
	{
		s_unit *unit = UNIT_GET(unit_index);

		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			long last_parent_index = unit->replicated_parent_index;

			if (unit->parent_index != last_parent_index || unit->parent_seat_index != unit->replicated_seat_index)
			{
				if (unit_action_active(unit_index, 0x1f) && last_parent_index == NONE)
				{
					unit_action_interrupt(unit_index, 0x1f);
				}
				if (!unit_action_active(unit_index, 0x1d) && !unit_action_active(unit_index, 0x1e) &&
					!unit_action_active(unit_index, 0x20))
				{
					unit_request_by_type(unit_index, 0x1e);
				}
			}
		}
		if (unit->parent_index == NONE && unit->replicated_parent_index != NONE)
		{
			s_unit_request request;

			request.type = 0x1c;
			request.vehicle_entry.object_index = unit->replicated_parent_index;
			request.vehicle_entry.seat_index = unit->replicated_seat_index;
			request.vehicle_entry.skips_entry_animation = unit_action_active(unit_index, 0x1f) != false;
			request.vehicle_entry.forces_seat_entry = true;
			unit_request_dispatch(unit_index, &request);
		}
	}
}

/* whether the unit may ready the weapon in a state: always in a vehicle,
   never from a seat without bit 5, else by unit_animation_supports_weapon; never while +0x13c
   is set and the weapon has bit 29 at +0x12c */
// @retail 0xcd6a0
bool __stdcall unit_can_ready_weapon(long unit_index, long unknown, long weapon_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *weapon_tag_bytes = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
	long seat_state_name;
	bool seat_blocks;
	bool result;

	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_seat_definition *seat =
			&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index];

		seat_state_name = seat->label;
		seat_blocks = !(TEST_FIELD_BIT((*(dword *)&seat->flags >> 5) & 1));
	}
	else
	{
		seat_state_name = 0x7000101;
		seat_blocks = false;
	}
	if (unknown == NONE || unknown == 0x7000101)
	{
		unknown = seat_state_name;
	}
	if ((1 << unit->type) & 2)
	{
		result = true;
	}
	else if (seat_blocks)
	{
		result = false;
	}
	else
	{
		byte available = unit_animation_supports_weapon(unit_index, unknown, *(long *)(weapon_tag_bytes + 0x288),
			*(long *)(weapon_tag_bytes + 0x28c));

		result = *(bool *)&available;
	}
	if (unit->player_index != NONE && TEST_FIELD_BIT((*(dword *)(weapon_tag_bytes + 0x12c) >> 29) & 1))
	{
		result = false;
	}
	return result;
}

/* gives the unit a starting profile (the globals' +0xfc, 0x44 bytes each):
   resets it first when asked, then its two weapons, its two reals and
   its grenades */
// @retail 0xcce00
void unit_apply_starting_profile(long unit_index, short starting_profile_index, bool reset, bool flag)
{
	long const *reference = &unit_index;

	if (*reference != NONE && starting_profile_index != NONE)
	{
		byte *profile = *(byte **)((byte *)g_scenario + 0xfc) + starting_profile_index * 0x44;
		s_unit *unit = UNIT_GET(unit_index);

		if (reset)
		{
			unit_strip_weapons(unit_index);
			unit->shield_vitality = 1.0f;
			unit->body_vitality = 1.0f;
			*(word *)unit->grenade_counts = 0;
		}
		s_unit_starting_weapon *weapon = (s_unit_starting_weapon *)(profile + 0x28);
		for (long i = 2; i != 0; i--, weapon++)
		{
			if (weapon->tag_index != NONE)
			{
				long weapon_index = unit_create_profile_weapon(weapon, unit_index, flag);

				if (weapon_index != NONE && !unit_give_weapon(unit_index, weapon_index, 1))
				{
					object_request_deletion(weapon_index);
				}
			}
		}
		unit->shield_vitality -= *(real *)(profile + 0x24);
		unit->body_vitality -= *(real *)(profile + 0x20);
		for (long j = 0; j < 2; j++)
		{
			unit->grenade_counts[j] += profile[0x40 + j];
		}
	}
}

/* whether the unit is free to act: not riding, performing none of the
   actions 0x1a, 0x1b, 0x16, 8, 0x12, 0, 1, 0xa and 0xb (0xe6fe0), and
   neither hand's weapon busy (weapon_magazine_is_busy); the hands are read through a
   copy of the object pool, which looks the unit up again after the calls */
// @retail 0xc85c0
bool unit_can_zoom(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = true;
	s_record_pool *objects = g_object_headers;

	if (unit->parent_index != NONE || unit_action_active(unit_index, 0x1a) || unit_action_active(unit_index, 0x1b) ||
		unit_action_active(unit_index, 0x16) || unit_action_active(unit_index, 8) ||
		unit_action_active(unit_index, 0x12) || unit_action_active(unit_index, 0) ||
		unit_action_active(unit_index, 1) || unit_action_active(unit_index, 0xa) ||
		unit_action_active(unit_index, 0xb))
	{
		result = false;
	}
	if (result)
	{
		for (long hand = 0; hand < 2; hand++)
		{
			short index = (&((s_unit_header *)objects->data)[unit_index & 0xffff].unit->current_weapon_index)[hand];
			long weapon_index = NONE;

			if (index != NONE)
			{
				weapon_index = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit->weapon_object_indices[index];
			}
			if (weapon_index != NONE && weapon_magazine_is_busy(weapon_index, NONE))
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

/* a unit's scenario placement data (the part the unit reads) */
struct s_unit_placement
{
	real initial_body_vitality;
	byte flags;
};

/* places the unit from the scenario: its +0xec and flags, and, when the
   placement says so, starts it dead (animation, damage, no weapons or
   grenades) */
// @retail 0xc42e0
void __stdcall unit_apply_placement(long unit_index, void const *placement)
{
	s_unit_placement const *data = (s_unit_placement const *)placement;
	s_unit *unit = UNIT_GET(unit_index);

	if (data->initial_body_vitality > 0.0f)
	{
		unit->body_vitality = data->initial_body_vitality;
	}
	if (data->flags & 4)
	{
		unit->state_flags |= 0x1000;
	}
	unit->object_flags |= 0x8000;
	if (data->flags & 1)
	{
		unit->state_flags |= 0x40;
		unit_play_damage_reaction(unit_index, 3, NONE, 0);
		s_unit_animation *animation = UNIT_ANIMATION(UNIT_GET(unit_index));
		if (animation->graph_tag_index != NONE && animation->channel_graph_tag_index != NONE && animation->channel_animation_index != NONE &&
			animation->name == 0xc000043)
		{
			unit_animation_seek(unit_index, 0.1f, true);
		}
		unit->body_vitality = 0.0f;
		unit->shield_vitality = 0.0f;
		object_mark_body_depleted(unit_index, g_damage_owner_none, false, false);
		object_mark_shield_depleted(unit_index);
		unit_strip_weapons(unit_index);
		carried_equipment_delete(unit_index);
		*(word *)unit->grenade_counts = 0;
		unit_on_death(unit_index, NONE, 0, true, false);
		object_refresh_nodes_and_bounds(unit_index);
	}
}

/* picks up a grenade: when the globals allow its type (+0x104, 0x2c bytes
   each) and the unit carries fewer than the type's maximum, counts it,
   tells the player code, and deletes it */
// @retail 0xccba0
bool __stdcall unit_pick_up_grenade(long unit_index, long grenade_index)
{
	s_unit *grenade = UNIT_GET(grenade_index);
	byte *definition = UNIT_DEFINITION_GET(grenade);
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;

	if (*(void **)((byte *)g_globals_tag + 0x100))
	{
		short *maximum = (short *)(*(byte **)((byte *)g_globals_tag + 0x104) + *(short *)(definition + 0x12e) * 0x2c);

		if (maximum && unit->grenade_counts[*(short *)(definition + 0x12e)] < *maximum)
		{
			if (unit->player_index != NONE)
			{
				player_hint_on_grenade_pickup(unit->player_index);
			}
			if (g_current_game_options->mode != 4)
			{
				unit->grenade_counts[*(short *)(definition + 0x12e)]++;
				simulation_object_mark_changed(unit_index, 0x400000);
				simulation_event_send_pickup_grenade(unit_index, grenade->definition_index);
				long controller = unit_get_player_index(unit_index) == NONE ? NONE :
					*(short *)((byte *)g_player_records->data + (unit_get_player_index(unit_index) & 0xffff) * 0x21c + 0x28);
				if (controller != NONE)
				{
					equipment_play_object_pickup_sound(grenade_index);
				}
				object_request_deletion(grenade_index);
				result = true;
			}
		}
	}
	return result;
}

/* an iterator over the units (as projectile_find_first's over the projectiles): the
   current one, then the object iterator */
struct s_unit_list_iterator
{
	s_unit *datum;
	s_object_table_cursor iterator;
};

/* finds a unit that is dying or down: performing action 0x16, 0x1a or
   0x1b (0xe6fe0), or in animation 0xc000043 or 0xd000042 without flag 2
   at +0x33e and bit 0 at its animation's +0x6c */
// @retail 0xcc170
bool __stdcall units_find_attacking_or_dying(long *value)
{
	s_unit_list_iterator iterator;

	object_iterator_new(&iterator.iterator, 3, 1);
	while ((iterator.datum = (s_unit *)object_advance_walk(&iterator.iterator)) != 0)
	{
		long unit_index = iterator.iterator.object_index;
		long name = unit_animation_name(unit_index);
		s_unit *object = iterator.datum;

		if (unit_action_active(unit_index, 0x16) || unit_action_active(unit_index, 0x1a) ||
			unit_action_active(unit_index, 0x1b))
		{
			*value = unit_index;
			return true;
		}
		if ((name == 0xc000043 || name == 0xd000042) && !TEST_FIELD_BIT((*(word const *)((byte *)object + object->animation_control_offset) >> 2) & 1) &&
			!(*((byte *)object + object->animation_offset + 0x6c) & 1))
		{
			*value = unit_index;
			return true;
		}
	}
	return false;
}

/* the next weapon slot from the given one in a direction whose weapon the
   unit may ready in the state (unit_can_ready_weapon), not its second hand's; prefers
   weapons with bit 3 at +0x12c, then (direction 0) the newest */
// @retail 0xcdeb0
short __stdcall unit_find_next_weapon_slot(long unit_index, long state_name, short slot, short direction)
{
	s_unit *unit = UNIT_GET(unit_index);
	short result = NONE;
	bool result_flag = false;
	long best = 0;
	slot = slot != NONE ? (slot + direction + 4) % 4 : 0;
	short i = slot;

	do
	{
		if (unit->weapon_object_indices[i] != NONE &&
			unit_can_ready_weapon(unit_index, state_name, unit->weapon_object_indices[i]) && i != unit->next_weapon_index)
		{
			long weapon_index = unit->weapon_object_indices[i];
			long time = unit->last_weapon_ready_time[i];
			bool flag = (*(dword *)(UNIT_DEFINITION_GET(UNIT_GET(weapon_index)) + 0x12c) >> 3) & 1;
			bool better;

			if (result == NONE)
			{
				better = true;
			}
			else if (result_flag)
			{
				better = false;
			}
			else if (flag)
			{
				better = true;
			}
			else if (direction == 0)
			{
				better = time > best;
			}
			else
			{
				better = false;
			}
			if (better)
			{
				result = i;
				best = time;
				result_flag = flag;
			}
		}
		i = direction < 0 ? (i + 3) % 4 : (i + 1) % 4;
	} while (i != slot);
	return result;
}

/* starts (state 1, its timer from 0xc5340, flag 3) or ends (state 2, ten
   seconds) the unit's state +0x2bc while its player is in state 1 at
   +0x88 (or the campaign flag allows it), with the globals' sounds */
// @retail 0xc5740
void unit_camouflage_switch(long unit_index, bool start)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->player_index != NONE)
	{
		byte state = *((byte *)g_player_records->data + (unit->player_index & 0xffff) * 0x21c + 0x88);

		if (state == 1 || (g_current_game_options->state == 1 && g_campaign_modifiers_active[0]))
		{
			if (start)
			{
				if (unit->parent_seat_index == NONE && !unit->camouflage_state)
				{
					unit->camouflage_state = 1;
					unit->camouflage_ticks = unit_camouflage_get_duration_ticks();
					unit->state_flags |= 8;
					unit->camouflage_fade_rate = g_game_time_globals->ticks_per_second * 0.05f;
					unit_play_toggle_sound(unit_index, 0);
				}
				else
				{
					unit_play_toggle_sound(unit_index, 2);
				}
			}
			else if (unit->camouflage_state == 1)
			{
				unit->camouflage_state = 2;
				unit->camouflage_ticks = (short)unit_round(g_game_time_globals->ticks_per_second * 10.0f);
				unit->state_flags &= ~8;
				unit->camouflage_fade_rate = g_game_time_globals->ticks_per_second * 0.1f;
				unit_play_toggle_sound(unit_index, 1);
			}
		}
	}
}

/* plays the sounds of a unit's impact: its weapon's (+0x58) when it holds
   a weapon that allows it (weapon_is_melee_weapon), else the globals' material sound
   (+0x154, 0xb4 bytes each) and the definition's +0xac */
// @retail 0xceee0
void __stdcall unit_play_melee_impact_sounds(long unit_index, long definition_index, c_surface_material_index material_index, point3f const *point,
	vector3f const *forward)
{
	s_unit *unit = UNIT_GET(unit_index);
	short index = unit->current_weapon_index;

	if (index != NONE)
	{
		long weapon_index = unit->weapon_object_indices[index];

		if (weapon_index != NONE && weapon_is_melee_weapon(weapon_index))
		{
			s_record_pool *objects = g_object_headers;
			s_object_definition const *weapon_tag =
				(s_object_definition const *)UNIT_DEFINITION_GET(((s_unit_header *)objects->data)[weapon_index & 0xffff].unit);

			if (weapon_tag->footstep_effects.tag_index != NONE)
			{
				byte *root = (byte *)((s_unit_header *)objects->data)[object_get_root(weapon_index) & 0xffff].unit;

				material_effects_play(weapon_tag->footstep_effects.tag_index, unit_index, 0xf, 0, material_index,
					point, forward, (long)(root + 0x70), (s_location const *)(root + 0x28), 1.0f);
			}
			return;
		}
	}
	long tag_index = *(long *)(global_material_get(material_index.m_index) + 0x64);
	if (tag_index != NONE)
	{
		sound_play_on_node(unit_index, NONE, g_real_math_origin3d, g_real_math_forward3d, 1.0f, tag_index);
	}
	if (definition_index != NONE)
	{
		byte const *damage_tag = g_tag_instances[definition_index & 0xffff].bytes;

		if (*(long *)(damage_tag + 0xac) != NONE)
		{
			sound_play_on_node(unit_index, NONE, g_real_math_origin3d, g_real_math_forward3d, 1.0f, *(long *)(damage_tag + 0xac));
		}
	}
}

/* forgets an object everywhere the unit refers to it: +0x248, +0x24c, its
   weapon slots (and hands), +0x238, the seat it last had and its
   animation state's targets */
// @retail 0xced30
void __stdcall unit_on_object_removed(long unit_index, long object_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->driver_index == object_index)
	{
		unit->driver_index = NONE;
	}
	if (unit->gunner_index == object_index)
	{
		unit->gunner_index = NONE;
	}
	long *slot;
	long i;

	for (i = 0, slot = unit->weapon_object_indices; i < 4; i++, slot++)
	{
		if (*slot == object_index)
		{
			if (i == unit->current_weapon_index)
			{
				unit->current_weapon_index = NONE;
			}
			if (i == unit->next_weapon_index)
			{
				unit->next_weapon_index = NONE;
			}
			unit_set_slot_weapon((short)i, NONE, 4, unit_index);
		}
	}
	if (unit->current_weapon_index == NONE)
	{
		unit->desired_primary_slot = (char)unit_find_next_weapon_slot(unit_index, NONE, NONE, 0);
	}
	if (unit->equipment_index == object_index)
	{
		unit->equipment_index = NONE;
	}
	if (unit->replicated_parent_index == object_index)
	{
		unit->replicated_parent_index = NONE;
		unit->replicated_seat_index = NONE;
	}
	s_unit *again = UNIT_GET(unit_index);
	byte *state = (byte *)again + again->actions_offset;
	if (*(long *)(state + 0x10) == object_index)
	{
		*(long *)(state + 0x10) = NONE;
		*(short *)(state + 0x14) = NONE;
	}
	if (*(long *)(state + 0x18) == object_index)
	{
		*(long *)(state + 0x18) = NONE;
	}
}

/* the request a weapon event sends the unit holding the weapon (and the
   unit +0x24c names): by the event type, for its first or second hand */
// @retail 0xc9d00
void __stdcall unit_on_weapon_state_changed(long unit_index, long weapon_index, long type)
{
	if (type)
	{
		s_record_pool *objects = g_object_headers;
		short index = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit->current_weapon_index;
		long current_weapon_index = NONE;

		if (index != NONE)
		{
			current_weapon_index = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit->weapon_object_indices[index];
		}
		bool first = weapon_index == current_weapon_index;
		bool second = weapon_index == unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->next_weapon_index);
		long action;

		if (first)
		{
			switch (type)
			{
			case 3:
				action = 4;
				break;
			case 4:
				action = 5;
				break;
			case 1:
				action = 2;
				break;
			case 2:
				action = 3;
				break;
			case 7:
				action = 6;
				break;
			case 8:
				action = 7;
				break;
			default:
				return;
			}
		}
		else if (second)
		{
			switch (type)
			{
			case 3:
				action = 0xe;
				break;
			case 4:
				action = 0xf;
				break;
			case 1:
				action = 0xc;
				break;
			case 2:
				action = 0xd;
				break;
			case 7:
				action = 0x10;
				break;
			case 8:
				action = 0x11;
				break;
			default:
				return;
			}
		}
		else
		{
			return;
		}
		unit_request_by_type(unit_index, action);
		s_unit *unit = UNIT_GET(unit_index);
		if (unit->gunner_index != NONE)
		{
			unit_request_by_type(unit->gunner_index, action);
		}
	}
}

/* evens out two motions: the one that would finish first gives up part of
   its acceleration so both end together (or stops when its speed would
   vanish) */
// @retail 0xc75d0
void unit_turn_motion_synchronize(s_unit_motion *a, s_unit_motion *b, real scale)
{
	if (!a->done && !b->done)
	{
		real total_a = a->braking_duration + a->coast_time + a->ramp_up_duration;
		real total_b = b->braking_duration + b->coast_time + b->ramp_up_duration;
		real difference;
		s_unit_motion *motion;

		if (a->ramp_up_duration > 0.0f && total_b > total_a)
		{
			difference = total_b - total_a;
			motion = a;
		}
		else if (b->ramp_up_duration > 0.0f && total_a > total_b)
		{
			motion = b;
			difference = total_a - total_b;
		}
		else
		{
			return;
		}
		if (motion)
		{
			real x = (difference + motion->coast_time) * scale;
			real speed = (real)fabs(motion->ramp_up_duration * motion->acceleration + motion->velocity);
			real step = ((real)sqrt(x * x - (0.0f - speed * difference) * scale * 4.0f) - x) / (scale + scale);
			real limit = motion->ramp_up_duration > motion->braking_duration ? motion->braking_duration :
				motion->ramp_up_duration;

			if (step > limit)
			{
				step = motion->ramp_up_duration > motion->braking_duration ? motion->braking_duration :
					motion->ramp_up_duration;
			}
			if (step > 0.0f)
			{
				real velocity = (motion->ramp_up_duration - step) * motion->acceleration + motion->velocity;

				if (0.0001f > (real)fabs(velocity))
				{
					motion->done = true;
					motion->ramp_up_duration = 0.0f;
					motion->braking_duration = 0.0f;
					motion->coast_time = 0.0f;
					return;
				}
				motion->ramp_up_duration -= step;
				motion->braking_duration -= step;
				motion->coast_time = ((motion->acceleration * step + velocity * 2.0f) * step) / velocity;
			}
		}
	}
}

/* moves the unit's two fades toward their targets each tick: +0x2b0 by
   +0x2b8 per second up to 1 while flag 3 is set (set here when its team
   +0x138 is not at peace with the campaign's team 16), else down to 0;
   +0x2b4 by a third per second by flag 4 */
// @retail 0xc6810
void unit_camouflage_update(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool clamped = false;

	if (unit->actor_index != NONE && g_current_game_options->state == 1 && g_campaign_modifiers_active[2] && team_is_enemy(1, unit->team))
	{
		unit->state_flags |= 8;
	}
	if (TEST_FIELD_BIT((unit->state_flags >> 3) & 1))
	{
		unit->camouflage_strength += unit->camouflage_fade_rate * g_game_time_globals->rate;
		if (unit->camouflage_strength > 1.0f)
		{
			unit->camouflage_strength = 1.0f;
			clamped = true;
		}
	}
	else
	{
		unit->camouflage_strength -= unit->camouflage_fade_rate * g_game_time_globals->rate;
		if (0.0f > unit->camouflage_strength)
		{
			unit->camouflage_strength = 0.0f;
			clamped = true;
		}
	}
	if (clamped)
	{
		s_unit *current = UNIT_GET(unit_index);

		if (current->replication_entity_index != NONE)
		{
			simulation_entity_mark_changed(current->replication_entity_index, 0x800000);
		}
	}
	if (TEST_FIELD_BIT((unit->state_flags >> 4) & 1))
	{
		unit->extended_camouflage_fade += g_game_time_globals->rate * 0.33333334f;
		if (unit->extended_camouflage_fade > 1.0f)
		{
			unit->extended_camouflage_fade = 1.0f;
		}
	}
	else
	{
		unit->extended_camouflage_fade -= g_game_time_globals->rate * 0.33333334f;
		if (0.0f > unit->extended_camouflage_fade)
		{
			unit->extended_camouflage_fade = 0.0f;
		}
	}
}

/* drops a weapon of the unit: from its first hand by request 9, from its
   second hand by request 0x13 (both through 0xe6900), else from its slot
   (unit_remove_weapon_from_slot); retail has unit_request_dispatch expanded in the first branch only, so that
   branch is written out and inline_depth(0) keeps the second a call */
#pragma inline_depth(0)
// @coldspear (#104, 2026-10-30): reading the request definition g_unit_request_definition_table[9] through a volatile pointer gives 26,
// not kept: retail re-reads the definition there.
// @retail 0xce520
void unit_drop_weapon(long unit_index, long weapon_index, bool flag)
{
	s_unit *unit = UNIT_GET(unit_index);
	long slot = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (unit->weapon_object_indices[i] == weapon_index)
		{
			slot = i;
			break;
		}
	}
	if (slot == unit->current_weapon_index)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 9;
		request.playback_options.animation_variant = !flag;
		s_unit_request_definition *definition = g_unit_request_definition_table[9];

		object_wake_with_parents(unit_index);
		bool result = definition->perform(unit_index, &request);
		if (unit_index != NONE)
		{
			s_unit *requester = UNIT_GET(unit_index);

			if (requester->player_index != NONE)
			{
				byte *player = (byte *)g_player_records->data + (requester->player_index & 0xffff) * 0x21c;

				/* two reads of the controller: retail keeps the player pointer and loads +0x28 from it */
				if (*(short *)(player + 0x28) != NONE)
				{
					player_request_history_record((s_time_entry *)((byte *)g_player_request_globals + *(short *)(player + 0x28) * 0x1b0 + 0x150),
						(short)request.type, result);
				}
			}
		}
	}
	else if (slot == unit->next_weapon_index)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x13;
		request.playback_options.animation_variant = !flag;
		unit_request_dispatch(unit_index, &request);
	}
	else
	{
		unit_remove_weapon_from_slot(unit_index, slot, 0, flag);
	}
}

#pragma inline_depth()

/* where the unit's camera sits and its camera data: its seat's marker on
   the parent (when the parent has it), else the unit itself */
// @retail 0xd1080
bool unit_get_acceleration_frame(long unit_index, transform4x3f *matrix, s_unit_camera_data *camera)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;

	matrix->scale = 1.0f;
	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_seat_definition *seat =
			&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index];
		s_object_marker marker;
		long label = *(long *)((byte *)seat + 8);

		if (object_find_markers(unit->parent_index, label, &marker, 1, false))
		{
			*matrix = marker.matrix;
			object_get_world_position(unit->parent_index, &matrix->position);
			*camera = *(s_unit_camera_data const *)((byte *)seat + 0x24);
			result = true;
		}
	}
	else
	{
		s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
		object_get_world_position(unit_index, &matrix->position);
		matrix->forward = unit->forward;
		matrix->up = unit->up;
		*camera = *(s_unit_camera_data const *)&definition->unit.acceleration;
		result = true;
	}
	return result;
}

/* the state of a unit's weapon use: 6 or 5 for the flags when asked, 7
   past the definition's limit at +0x114, else 3; otherwise unit_get_flinch_severity's
   range (2 when forced, at most 1 when held), clamped to 1 for players */
// @retail 0xc9770
long __stdcall unit_choose_damage_reaction(long unit_index, bool flag, bool a, bool b, bool held, bool force, real c, real d)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *definition = UNIT_DEFINITION_GET(unit);
	long result = 0;
	long range = 0;

	if (flag)
	{
		if (a)
		{
			result = 6;
		}
		else if (b)
		{
			result = 5;
		}
		else if (*(real *)(definition + 0x114) > 0.0f && unit->recent_body_damage + d > *(real *)(definition + 0x114))
		{
			result = 7;
		}
		else
		{
			result = 3;
		}
	}
	else if (!TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted))
	{
		unit_get_flinch_severity(unit_index, &range, c, d);
		if (force)
		{
			result = 2;
		}
		else if (held && range > 1)
		{
			result = 1;
		}
		else
		{
			result = range;
		}
		if (TEST_FIELD_BIT((unit->state_flags >> 5) & 1) || (g_current_game_options->state == 1 && g_campaign_modifiers_active[7]) ||
			unit->player_index != NONE)
		{
			if (result > 1)
			{
				result = 1;
			}
		}
	}
	return result;
}

/* whether the object's root, simulated by Havok and not keyframed, has
   something in the way (collision_point_is_inside_solid from its main rigid body's position) */
// @retail 0xcc460
bool __stdcall object_root_is_outside_world(long object_index)
{
	long root_index = NONE;

	for (long index = object_index; index != NONE; index = UNIT_GET(index)->parent_index)
	{
		root_index = index;
	}
	byte *header = (byte *)g_object_headers->data + (root_index & 0xffff) * 0xc;
	s_unit *root = ((s_unit_header *)header)->unit;
	bool result = false;

	if (*(short *)(header + 4) != NONE && (header[2] & 1) && (header[2] & 0x40) &&
		TEST_FIELD_BIT((root->rigid_body_flags >> 6) & 1) && root->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(root->havok_component_index);
		long rigid_body_index = havok_component_main_body_index((s_small_index const *)component);

		if (rigid_body_index != NONE)
		{
			result = false;
			if (!((byte *)havok_component_rigid_body_get(rigid_body_index, component))[0x40] &&
				!havok_component_rigid_body_keyframed(rigid_body_index, component))
			{
				point3f const *position =
					(point3f const *)(*(byte **)((byte *)havok_component_rigid_body_get(rigid_body_index, component) + 0x3c) + 0x70);
				real z = position->z;
				real x = position->x;
				real y = position->y;
				point3f point;

				point.x = x;
				point.y = y;
				point.z = z;
				if (collision_point_is_inside_solid(0x14800005, (s_vehicle_ray const *)&point, root_index, object_index))
				{
					result = true;
				}
			}
		}
	}
	return result;
}

/* the unit's team (+0x138): its player's, else its actor's, else for a
   vehicle the team its riders share (riders in seats with bit 11 count
   apart; any disagreement leaves it NONE) */
// @retail 0xc6990
void unit_update_team(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted))
	{
		return;
	}
	if (unit->player_index != NONE)
	{
		unit->team = *((char *)g_player_records->data + (unit->player_index & 0xffff) * 0x21c + 0xc0);
		return;
	}
	if (unit->actor_index != NONE)
	{
		unit->team = *(short *)((byte *)g_actors->data + (unit->actor_index & 0xffff) * 0x888 + 0x24);
		return;
	}
	if (unit->type != 1)
	{
		return;
	}
	short team = NONE;
	short other_team = NONE;
	s_object_child_iterator iterator;

	unit_rider_iterator_begin(&iterator, unit_index);
	while (unit_rider_iterator_next(&iterator))
	{
		if (team != NONE && other_team != NONE)
		{
			break;
		}
		s_unit *rider = UNIT_GET(iterator.child_index);

		if (iterator.child_short != NONE && iterator.child_value != NONE)
		{
			s_unit_seat_definition *seat =
				&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(iterator.child_value)))[iterator.child_short];

			if (TEST_FIELD_BIT((*(dword *)&seat->flags >> 11) & 1))
			{
				other_team = rider->team;
			}
			else
			{
				team = rider->team;
			}
		}
	}
	if (team == NONE)
	{
		unit->team = NONE;
	}
	else if (team == other_team || other_team == NONE)
	{
		unit->team = team;
	}
	else
	{
		unit->team = NONE;
	}
}

/* the entry animation (of five) whose end point on the vehicle's seat is
   nearest the unit's center; the seat marker's position and that point */
// @retail 0xc7160
long __stdcall unit_choose_seat_entry_animation(long unit_index, short seat_index, long vehicle_index, long a, long b)
{
	point3f *marker_position = (point3f *)a;
	point3f *position = (point3f *)b;
	long result = NONE;
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(vehicle_index)))[seat_index];
	bool blocks = !((*(dword *)&seat->flags >> 5) & 1);
	long marker_name = *(long *)((byte *)seat + 8);
	real best_distance = 3.4028235e38f;
	s_object_marker marker;

	if (object_find_markers(vehicle_index, marker_name, &marker, 1, false))
	{
		if (marker_position)
		{
			*marker_position = marker.matrix.position;
		}
		for (long i = 0; i < 5; i++)
		{
			transform4x3f offset;

			if (unit_animation_get_start_matrix(unit_index, seat->label, g_unit_seat_entry_animation_table[i], 1, &offset, blocks))
			{
				transform4x3f matrix;

				vector3f delta;

				matrix4x3_concatenate(&marker.matrix, &offset, &matrix);
				delta.i = matrix.position.x - unit->bounds_center.x;
				delta.j = matrix.position.y - unit->bounds_center.y;
				delta.k = matrix.position.z - unit->bounds_center.z;
				real distance = (delta.k * delta.k + delta.i * delta.i) + delta.j * delta.j;

				if (best_distance > distance || result == NONE)
				{
					result = g_unit_seat_entry_animation_table[i];
					best_distance = distance;
					if (position)
					{
						*position = matrix.position;
					}
				}
			}
		}
	}
	return result;
}

/* throws away all the unit's grenades: outside mode 4 each one becomes a
   grenade object that is dropped (unit_discard_object) */
// @retail 0xceb30
void __stdcall unit_scatter_grenades(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	for (long type = 0; type < 2; type++)
	{
		byte *globals = (byte *)g_globals_tag;
		byte *grenade = *(void **)(globals + 0x100) ? *(byte **)(globals + 0x104) + type * 0x2c : NULL;

		if (grenade && unit->grenade_counts[type] > 0)
		{
			do
			{
				if (g_current_game_options->mode != 4)
				{
					byte data[0xc4];

					object_placement_set_defaults(data, *(long *)(grenade + 0x20), unit_index, 0);
					long grenade_index = object_new_from_placement(data);
					if (grenade_index != NONE)
					{
						item_set_owner_unit(grenade_index, unit_index);
						item_put_in_inventory(grenade_index);
						long drop_mode = 0;
						byte *grenade_definition = UNIT_DEFINITION_GET(UNIT_GET(grenade_index));

						if (TEST_FIELD_BIT((UNIT_GET(unit_index)->state_flags >> 16) & 1))
						{
							drop_mode = 1;
						}
						if (*(long *)(grenade_definition + 0x38) == NONE)
						{
							drop_mode = 1;
						}
						item_take_out_of_inventory(grenade_index);
						item_set_owner_unit(grenade_index, NONE);
						if (drop_mode == 1)
						{
							object_request_deletion(grenade_index);
						}
						else
						{
							long name = 0;

							switch (drop_mode)
							{
							case 2:
								name = 0xa0005ad;
								break;
							case 3:
								name = 0x9000536;
								break;
							}
							unit_toss_object(unit_index, name, grenade_index, 1.0f);
						}
					}
				}
			} while (--unit->grenade_counts[type] > 0);
		}
	}
}

/* puts a weapon of a definition (and a value at +0x17e) in the unit's slot,
   dropping the one there; sets the unit's +0x210 and +0x214 and, when the
   unit had no weapon, raises it (request 8) */
// @retail 0xd09c0
void __stdcall unit_replace_slot_weapon(long unit_index, long slot_index, long definition_index, short value, dword const *state)
{
	long count = 0;
	s_unit *unit = unit_at_masked_index(unit_index);
	long current_definition_index = NONE;
	short current_value = NONE;
	long weapon_index = unit->weapon_object_indices[slot_index];

	if (weapon_index != NONE)
	{
		s_unit *weapon = UNIT_GET(weapon_index);

		current_definition_index = weapon->definition_index;
		current_value = *(short *)((byte *)weapon + 0x17e);
	}
	if (unit->weapon_object_indices[0] != NONE)
	{
		count = 1;
	}
	if (unit->weapon_object_indices[1] != NONE)
	{
		count++;
	}
	if (unit->weapon_object_indices[2] != NONE)
	{
		count++;
	}
	if (unit->weapon_object_indices[3] != NONE)
	{
		count++;
	}
	if (current_definition_index == definition_index && current_value == value)
	{
		return;
	}
	if (weapon_index != NONE)
	{
		unit_drop_weapon(unit_index, weapon_index, false);
		weapon_index = NONE;
	}
	if (definition_index != NONE)
	{
		byte data[0xc4];

		object_placement_set_defaults(data, definition_index, unit_index, 0);
		weapon_index = object_new_from_placement(data);
		if (weapon_index != NONE)
		{
			if (value != NONE)
			{
				game_engine_register_objective(weapon_index, value);
			}
			unit_set_slot_weapon((short)slot_index, weapon_index, NONE, unit_index);
			if (unit->player_index != NONE)
			{
				player_reset_weapon_selection(unit->player_index);
			}
		}
	}
	s_unit *again = UNIT_GET(unit_index);
	*(dword *)&again->weapon_selection_version = *state;
	again->weapon_set_version = again->weapon_selection_version;
	if (count == 0 && weapon_index != NONE && unit->desired_primary_slot == slot_index)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 8;
		request.playback_options.animation_variant = true;
		request.playback_options.should_hold_animation = true;
		unit_request_dispatch(unit_index, &request);
	}
}

/* damages the unit with a damage definition from its center against its
   velocity +0x168 (in mode 4, through its player's controller) */
// @retail 0xd03e0
void unit_apply_weapon_recoil_damage(long unit_index, long definition_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (g_current_game_options->mode == 4)
	{
		if (unit_get_player_index(unit_index) != NONE)
		{
			long player_index = unit_get_player_index(unit_index);
			long controller = *(short *)((byte *)g_player_records->data + (player_index & 0xffff) * 0x21c + 0x28);

			if (controller != NONE)
			{
				/* retail also writes a zero short after the team */
				struct { long player_index; long object_index; short team; short padding; } owner = { NONE, NONE, NONE, 0 };
				vector3f direction;

				/* retail zeroes .j and .k before filling the vector */
				memset(&direction.j, 0, 2 * sizeof(real));

				direction.i = 0.0f - unit->aim_direction.i;
				direction.j = 0.0f - unit->aim_direction.j;
				direction.k = 0.0f - unit->aim_direction.k;
				camera_effects_on_damage(controller, definition_index, &owner, &direction, 0, 1.0f, 1.0f, 0);
			}
		}
	}
	else
	{
		s_damage_event damage;

		damage.material_index = NONE;
		damage_event_initialize(&damage, definition_index);
		damage.flags |= 8;
		damage.direction.i = 0.0f - unit->aim_direction.i;
		damage.direction.j = 0.0f - unit->aim_direction.j;
		damage.direction.k = 0.0f - unit->aim_direction.k;
		damage.origin = unit->bounds_center;
		damage.position = unit->bounds_center;
		damage_apply_to_object(&damage, unit_index, NONE, NONE, NONE, 0);
	}
}

/* what a unit's melee hit: an object, or a surface */
#include "unit_hit.h"

/* applies the unit's melee damage to what it hit (a device of type 7 with
   bit 5 at +0x1cc is triggered first), then ends its state +0x2bc */
// @retail 0xcfc90
void __stdcall unit_apply_melee_damage(long unit_index, long definition_index, s_unit_melee_hit const *hit)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_damage_event damage;
	s_object_marker marker;

	damage.material_index = NONE;
	damage_event_initialize(&damage, definition_index);
	damage.attack_category = hit->damage_reporting_type;
	damage.ignored_object_index = unit_index;
	damage.flags |= 1;
	damage.leaf_index = unit->leaf_index;
	*(long *)&damage.cluster_index = unit->cluster_and_bsp;
	object_get_damage_owner(unit_index, &damage.owner);
	object_find_markers(unit_index, 0x4000095, &marker, 1, false);
	damage.position = marker.matrix.position;
	damage.origin = unit->bounds_center;
	damage.direction = unit->aim_direction;
	damage.node_direction = unit->aim_direction;
	damage.material_index = hit->material_index;
	damage.scale = hit->damage_scale;
	if (hit->object_index != NONE)
	{
		if (UNIT_GET(hit->object_index)->type == 7)
		{
			long device_index = hit->object_index;

			if (*((byte *)UNIT_GET(device_index) + 0x1cc) & 0x20)
			{
				device_snap_position(device_index, 1.0f);
			}
		}
		damage_apply_to_object(&damage, hit->object_index, NONE, NONE, NONE, 0);
	}
	else if (hit->shatter_bit_slot != NONE)
	{
		breakable_surface_try_shatter(hit->level_instance_slot, hit->shatter_bit_slot, &damage, hit->bsp_surface_index);
	}
	unit_camouflage_switch(unit_index, false);
}

/* v multiplied by the scale, component by component */
static __forceinline void vector_scale_in_place(vector3f *v, real scale)
{
	v->i *= scale;
	v->j *= scale;
	v->k *= scale;
}

/* scales v to unit length and returns its old length, or 0 for a vector
   too short to normalize (items.cpp expands the same normalization) */
static inline real vector_normalize_in_place(vector3f *v)
{
#if GAME_BUILD
	real length = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k); /* no rounded sum: port/README.md, "Host differences" */
#else
	real length = (real)sqrt(length_sq3f(v));
#endif

	if (!(fabs(length) < 0.0001f))
	{
		vector_scale_in_place(v, 1.0f / length);
	}
	else
	{
		length = 0.0f;
	}
	return length;
}

/* whether a unit may enter the vehicle's seat from a marker: near enough
   (+0x98), facing it (+0xa0), the marker facing the unit (+0x9c), and
   moving with the vehicle (+0xa4) */
// @retail 0xc9040
bool vehicle_seat_accepts_approach(long vehicle_index, long unit_index, short seat_index, point3f const *position,
	vector3f const *forward)
{
	bool result = false;
	s_unit *unit = UNIT_GET(unit_index);
	byte *seat = (byte *)&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(vehicle_index)))[seat_index];
	point3f center;
	vector3f direction;
	real distance;

	unit_get_eye_position(unit_index, &center);
	vector3d_from_points3d(&center, position, &direction);
	distance = vector_normalize_in_place(&direction);
	if (*(real *)(seat + 0x98) > distance &&
		*(real *)(seat + 0xa0) >= unit_vector3f_angle_between(&unit->aim_direction, &direction) &&
		*(real *)(seat + 0x9c) >= 3.1415927f - unit_vector3f_angle_between(forward, &direction))
	{
		vector3f unit_velocity;
		vector3f vehicle_velocity;

		object_root_read_velocities(unit_index, &unit_velocity, 0);
		object_root_read_velocities(vehicle_index, &vehicle_velocity, 0);
		real dx = unit_velocity.i - vehicle_velocity.i;
		real dy = unit_velocity.j - vehicle_velocity.j;
		real dz = unit_velocity.k - vehicle_velocity.k;
		if (*(real *)(seat + 0xa4) >= (real)sqrt(dz * dz + dy * dy + dx * dx))
		{
			result = true;
		}
	}
	return result;
}

/* pushes the unit off its parent (when it is not seated; seated units
   get request 0x1e): detaches it with a push away from the parent's
   center, and wakes it */
// @retail 0xcc590
void unit_push_off_parent(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->parent_index == NONE)
	{
		return;
	}
	if (unit->parent_seat_index != NONE)
	{
		unit_request_by_type(unit_index, 0x1e);
		return;
	}
	point3f parent_center;
	point3f center;
	vector3f direction;

	object_get_world_position(unit->parent_index, &parent_center);
	object_get_world_position(unit_index, &center);
	direction.i = center.x - parent_center.x;
	direction.j = center.y - parent_center.y;
	direction.k = center.z - parent_center.z;
	if (vector3f_normalize_get_length(&direction) == 0.0f)
	{
		direction = unit->forward;
	}
	direction.i *= 0.6f;
	direction.j *= 0.6f;
	direction.k *= 0.6f;
	object_detach_from_parent(unit_index);
	{
		point3f position = unit->position;

		point_raise_into_structure(unit_index, &position);
		vector3f velocity;
		velocity.i = unit->linear_velocity.i + direction.i;
		velocity.j = unit->linear_velocity.j + direction.j;
		velocity.k = unit->linear_velocity.k + direction.k;
		object_set_position_and_axes(unit_index, &position, 0, 0, 0, false);
		object_change_velocities_and_wake(unit_index, &velocity, g_real_math_zero_vector3d);
	}
	s_unit *again = UNIT_GET(unit_index);
	if (TEST_FIELD_BIT(again->object_flags & 1))
	{
		again->object_flags &= ~1;
		if (object_root_is_in_clusters(unit_index))
		{
			object_relink_attached_lights(unit_index, 0, 1, 0, false);
		}
		object_refresh_cluster_record(unit_index);
	}
}

/* where a unit aims from, moved by the offset between a reference point
   and the unit's own point (its vehicle's, else its center): a free biped
   leaves it to 0xdef60; otherwise mode 3 uses its weapon's barrel, modes
   1-3 its marker 0x4000095, and other modes its center */
// @retail 0xcb500
void __stdcall unit_predict_aim_origin(long unit_index, short mode, point3f const *origin, vector3f const *forward,
	real const *offsets, point3f *point)
{
	s_unit *unit = UNIT_GET(unit_index);
	long parent_index = unit->parent_index;
	point3f reference;

	if (parent_index == NONE && !(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted)))
	{
		if (unit->type == 0)
		{
			biped_get_aim_origin(point, unit_index, mode, origin, forward, offsets);
			return;
		}
	}
	else if (unit->type == 0 && parent_index != NONE && UNIT_GET(parent_index)->type == 1)
	{
		long location;

		vehicle_get_ground_location(parent_index, &location, 0, &reference, 0, 0);
		if (location != NONE)
		{
			goto have_reference;
		}
	}
	object_get_world_position(unit_index, &reference);
have_reference:
	switch (mode)
	{
	case 3:
	{
		s_unit *holder = UNIT_GET(unit_index);
		short index = holder->current_weapon_index;

		if (index != NONE && holder->weapon_object_indices[index] != NONE &&
			weapon_barrel_get_position(holder->weapon_object_indices[index], 0, point))
		{
			break;
		}
	}
	// fall through
	case 1:
	case 2:
	{
		s_object_marker marker;

		object_find_markers(unit_index, 0x4000095, &marker, 1, false);
		*point = marker.matrix.position;
		break;
	}
	default:
		unit_get_eye_position(unit_index, point);
		break;
	}
	vector3f delta;

	delta.i = origin->x - reference.x;
	delta.j = origin->y - reference.y;
	delta.k = origin->z - reference.z;
	point->x += delta.i;
	point->y += delta.j;
	point->z += delta.k;
}

/* fades the unit's two definition-timed values (+0x25c, the definition's
   +0x1b8 entries) toward 1 while their condition holds, else toward 0:
   the first while +0x248 is set (or flag 1), the second while +0x24c is
   set apart from it; whether any moved */
// @retail 0xc5eb0
bool unit_fade_rider_presence(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *definition = UNIT_DEFINITION_GET(unit);
	bool result = false;

	if (!TEST_FIELD_BIT((*(dword *)(definition + 0xbc) >> 11) & 1))
	{
		unit_follow_network_seat(unit_index);
		unit_update_ride_acceleration(unit_index);
		if (TEST_FIELD_BIT((unit->state_flags >> 26) & 1) && g_current_game_options->mode != 4 && unit->parent_index != NONE &&
			unit->parent_seat_index != NONE)
		{
			bit_vector_set(&unit->state_flags, 26, false);
			unit_request_by_type(unit_index, 0x1e);
		}
		for (long i = 0; i < *(long *)(definition + 0x1b8); i++)
		{
			real const *time = (real const *)(*(byte **)(definition + 0x1bc) + i * 8);
			bool active = false;

			switch (i)
			{
			case 0:
				active = unit->driver_index != NONE || TEST_FIELD_BIT((unit->state_flags >> 1) & 1);
				break;
			case 1:
				active = unit->gunner_index != NONE && unit->gunner_index != unit->driver_index;
				break;
			}
			if (!(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted)) && active)
			{
				if (unit->seat_power[i] != 1.0f)
				{
					if (*time > 0.0f)
					{
						unit->seat_power[i] += 1.0f / (g_game_time_globals->ticks_per_second * *time);
					}
					else
					{
						unit->seat_power[i] = 1.0f;
					}
					if (unit->seat_power[i] > 1.0f)
					{
						unit->seat_power[i] = 1.0f;
					}
					result = true;
				}
			}
			else
			{
				if (unit->seat_power[i] != 0.0f)
				{
					if (*time > 0.0f)
					{
						unit->seat_power[i] -= 1.0f / (g_game_time_globals->ticks_per_second * *time);
					}
					else
					{
						unit->seat_power[i] = 0.0f;
					}
					if (0.0f > unit->seat_power[i])
					{
						unit->seat_power[i] = 0.0f;
					}
					result = true;
				}
			}
		}
	}
	return result;
}

/* turns a vector into the frame of a player's seat (seats without bit 4):
   built from the vehicle's up and the world's axes. The forward axis's j and
   k are written through axis: written as matrix fields, the transform at the
   end loads the input's k before j and multiplies its forward terms the other
   way round */
// @retail 0xcb810
bool unit_seat_transform_look_vector(long unit_index, vector3f *vector)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;

	if (unit->player_index != NONE)
	{
		short seat_index = unit->parent_seat_index;

		if (seat_index != NONE)
		{
			long parent_index = unit->parent_index;

			if (!TEST_FIELD_BIT((*(dword *)&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(parent_index)))[seat_index].flags >> 4) & 1))
			{
				vector3f forward;
				vector3f up;
				transform4x3f matrix;
				vector3f *axis = &matrix.forward;

				object_get_facing_in_world(parent_index, &forward, &up);
				matrix.forward.i = g_real_math_right3d->k * up.j - g_real_math_right3d->j * up.k;
				axis->j = g_real_math_right3d->i * up.k - g_real_math_right3d->k * up.i;
				axis->k = g_real_math_right3d->j * up.i - g_real_math_right3d->i * up.j;
				if (vector3f_normalize_get_length(axis) == 0.0f)
				{
					matrix.forward.i = g_real_math_down3d->k * up.j - g_real_math_down3d->j * up.k;
					axis->j = g_real_math_down3d->i * up.k - g_real_math_down3d->k * up.i;
					axis->k = g_real_math_down3d->j * up.i - g_real_math_down3d->i * up.j;
					vector3f_normalize_get_length(axis);
				}
				matrix4x3_from_forward_and_up(&matrix, axis, &up);
				real i = vector->i;
				real j = vector->j;
				real k = vector->k;
				vector->i = matrix.up.i * k + matrix.left.i * j + i * matrix.forward.i;
				vector->j = matrix.up.j * k + matrix.left.j * j + matrix.forward.j * i;
				vector->k = matrix.up.k * k + matrix.left.k * j + matrix.forward.k * i;
				result = true;
			}
		}
	}
	return result;
}

/* how the unit reacts to damage it took: sets the report's reaction
   (+0x50) from 0xc9770, after the biped's knockdown checks */
// @retail 0xc9e70
void unit_set_reaction_to_damage(long unit_index, dword flags, s_damage_event const *data, s_damage_report const *report)
{
	byte *bytes = (byte *)report;
	s_unit *unit = UNIT_GET(unit_index);
	byte *header = (byte *)g_object_headers->data + (unit_index & 0xffff) * 0xc;
	byte *local_98b918_2 = UNIT_DEFINITION_GET(unit);
	bool is_biped = (1 << header[3]) & 1;
	byte *damage = g_tag_instances[*(long *)(bytes + 8) & 0xffff].bytes + 0x10;
	bool hard = bytes[4] & 1;
	bool knocked_down = false;
	bool strong = hard && *(real *)(damage + 0x30) >= 10.0f;

	if (hard)
	{
		knocked_down = unit_animation_has_action(unit_index, 0x7000101, 0xd000042) && is_biped && biped_is_airborne(unit_index);
	}
	if (*(short *)damage == 3 && is_biped && TEST_FIELD_BIT((*(dword *)(UNIT_DEFINITION_GET(unit) + 0x1f0) >> 10) & 1))
	{
		biped_start_stun(unit_index);
	}
	bool ignore = false;
	bool held = false;
	bool force = false;
	*(long *)(bytes + 0x50) = 0;
	if ((data->flags & 0x10) || TEST_FIELD_BIT((damage[4] >> 4) & 1) || TEST_FIELD_BIT((unit->state_flags >> 19) & 1))
	{
		ignore = true;
	}
	header = (byte *)g_object_headers->data + (unit_index & 0xffff) * 0xc;
	dword type_bit = 1 << header[3];
	if (((type_bit & 1) && *((byte *)UNIT_GET(unit_index) + 0x3dc) == 2) || (type_bit & 2))
	{
		held = true;
	}
	else if ((flags & 2) || (flags & 0x100))
	{
		force = true;
	}
	else
	{
		if (unit->player_index != NONE)
		{
			held = true;
		}
		if (TEST_FIELD_BIT((*(dword *)(local_98b918_2 + 0xbc) >> 7) & 1) && !TEST_FIELD_BIT((damage[4] >> 2) & 1))
		{
			held = true;
		}
		if (TEST_FIELD_BIT((unit->state_flags >> 5) & 1))
		{
			held = true;
		}
		if (unit->death_delay_ticks > 0)
		{
			held = true;
		}
	}
	if (*(dword *)(damage + 4) & 0x4000)
	{
		force = true;
	}
	if (!ignore)
	{
		*(long *)(bytes + 0x50) = unit_choose_damage_reaction(unit_index, hard, strong, knocked_down, held, force,
			unit->recent_shield_damage + *(real *)(bytes + 0x48), unit->recent_body_damage + *(real *)(bytes + 0x44));
	}
}

/* the unit's exported function values by name (0 to 1), and whether each
   is active; two names come from its weapon (weapon_get_function_value) */
// @retail 0xc6b90
bool __stdcall unit_get_function_value(long unit_index, long name, real *value, bool *active)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool found = true;
	real result;

	switch (name)
	{
	case 0x90005a1:
		if (TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted) ||
			TEST_FIELD_BIT((unit->state_flags >> 18) & 1))
		{
			result = 0.0f;
		}
		else
		{
			result = 1.0f;
		}
		break;
	case 0x6000087:
		result = unit->crouch;
		break;
	case 0x5000581:
		result = unit_get_boost_fraction(unit_index);
		break;
	case 0x90006aa:
		result = vehicle_get_open_fraction(unit_index);
		break;
	case 0xb0006ab:
		result = 1.0f - vehicle_get_open_fraction(unit_index);
		break;
	case 0xd00059d:
		result = (byte)unit->aim_speed_fraction * (1.0f / 255.0f);
		break;
	case 0xe00059f:
		result = unit->default_overlay_weight;
		break;
	case 0xf0006bf:
		result = unit->throttle.k;
		break;
	case 0x11000088:
		result = unit->camouflage_strength;
		break;
	case 0x1100059b:
		result = unit->seat_power[0];
		break;
	case 0x1100059c:
		result = unit->seat_power[1];
		break;
	case 0x140005a2:
		result = unit->driver_index != NONE || TEST_FIELD_BIT((unit->state_flags >> 1) & 1) ? 1.0f : 0.0f;
		break;
	case 0x140005a3:
		result = unit->gunner_index != NONE ? 1.0f : 0.0f;
		break;
	case 0x160005a0:
		result = unit->flashlight_brightness;
		break;
	case 0x1800059e:
		result = unit->horizontal_aim_speed_fraction * (1.0f / 255.0f);
		break;
	default:
		found = false;
		break;
	}
	if (found)
	{
		if (0.0f > result)
		{
			result = 0.0f;
		}
		else if (result > 1.0f)
		{
			result = 1.0f;
		}
		*value = result;
		*active = result > 0.0f;
	}
	else if (name == 0xb0005a9 || name == 0x130005a8)
	{
		long weapon_name;
		short index;

		if (name == 0x130005a8)
		{
			weapon_name = 0xc000569;
		}
		else
		{
			weapon_name = 0xb0005a9;
		}
		index = unit->current_weapon_index;
		if (index != NONE && unit->weapon_object_indices[index] != NONE)
		{
			found = weapon_get_function_value(unit->weapon_object_indices[index], weapon_name, value, active);
		}
	}
	return found;
}

/* drops an object the unit held: detaches it (at a marker, 0x4000023 when
   the unit has it, else 0xa000798, unless named), throws it at a random
   speed in a cone around the unit's aim on top of the unit's velocity
   (capped at 4 unless the unit's +0xc0 bit 1 is set), and deletes it in
   state 1 when it has nowhere to go and is not a predicted copy (simulation_object_is_client_copy) */
// @retail 0xce6b0
void unit_toss_object(long unit_index, long name, long object_index, real scale)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit *object = UNIT_GET(object_index);

	if (name == NONE || name == 0)
	{
		s_object_marker marker;

		name = object_find_markers(unit_index, 0x4000023, &marker, 1, false) ? 0x4000023 : 0xa000798;
	}
	object_attach_by_markers(unit_index, name, object_index, 0);
	object_detach_from_parent(object_index);
	item_stand_upright(object_index);
	dword *seed = &g_random_seeds->deterministic_seed;
	/* a draw in [0.8, 1.2]; the conversion of the whole sum (what a range helper returning a real would make)
	   puts the speed's store ahead of the cone call's pointer setup, as retail has it */
	real speed = (real)(0.8f + (1.2f - 0.8f) * ((real)random_next(seed) * (1.0f / 65535.0f)));
	object->linear_velocity = *g_real_math_zero_vector3d;
	*(vector3f *)((byte *)object + 0x94) = *g_real_math_zero_vector3d;
	vector3f direction;
	random_vector_in_cone(seed, &unit->aim_direction, 0.0f, scale * 0.3926991f, &direction);
	speed *= scale;
	direction.i *= speed;
	direction.j *= speed;
	direction.k *= speed;
	{
		vector3f velocity;

		object_root_read_velocities(unit_index, &velocity, 0);
		direction.i = velocity.i + direction.i;
		direction.j = velocity.j + direction.j;
		direction.k = velocity.k + direction.k;
	}
	if (!TEST_FIELD_BIT((unit->rigid_body_flags >> 1) & 1))
	{
		real length_squared = direction.j * direction.j;
		length_squared += direction.k * direction.k;
		length_squared += direction.i * direction.i;

		if (length_squared > 16.0f)
		{
			real factor = 4.0f / (real)sqrt(length_squared);

			direction.i *= factor;
			direction.j *= factor;
			direction.k *= factor;
		}
	}
	object->stance_name = unit_index;
	item_apply_impulse(&direction, object_index, false);
	{
		point3f point;

		if (!object_move_out_of_wall(object_index, object_get_center_of_mass(unit_index, &point), unit_index))
		{
			if (!simulation_object_is_client_copy(object_index) && g_current_game_options->state == 1)
			{
				object_request_deletion(object_index);
			}
		}
	}
}

/* the player's unit's toggle on control bit 2 (+0x148): in campaign it
   flips flag 29 with its sounds and fades +0x264 in (a fifth of a second)
   or out (0.8 s) by it; in state 1 or with the campaign flag it runs the
   state +0x2bc and its timer instead */
// @retail 0xc50a0
void unit_update_light_toggle(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	long player_index = unit->player_index;

	if (player_index == NONE || g_current_game_options->state != 1)
	{
		return;
	}
	if (*((byte *)g_player_records->data + (player_index & 0xffff) * 0x21c + 0x88) == 1 || g_campaign_modifiers_active[0])
	{
		if ((byte)unit->input_buttons & 4)
		{
			if (unit->camouflage_state != 1)
			{
				unit_camouflage_switch(unit_index, true);
			}
			unit->state_flags ^= 0x8000;
		}
		short timer = unit->camouflage_ticks;
		if (timer > 0)
		{
			unit->camouflage_ticks = --timer;
			if (timer == 0)
			{
				switch (unit->camouflage_state)
				{
				case 1:
					unit_camouflage_switch(unit_index, false);
					break;
				case 2:
					unit_play_toggle_sound(unit_index, 3);
					unit->camouflage_state = 0;
					break;
				}
			}
		}
		return;
	}
	if ((byte)unit->input_buttons & 4)
	{
		if (TEST_FIELD_BIT((unit->state_flags >> 29) & 1))
		{
			unit_play_toggle_sound(unit_index, 4);
			bit_vector_set(&unit->state_flags, 29, false);
		}
		else
		{
			unit_play_toggle_sound(unit_index, 5);
			bit_vector_set(&unit->state_flags, 29, true);
			unit->flashlight_grace_time = 4.0f;
		}
	}
	if (TEST_FIELD_BIT((unit->state_flags >> 29) & 1))
	{
		if (unit->flashlight_grace_time > 0.0f)
		{
			unit->flashlight_grace_time -= g_game_time_globals->rate;
			if (0.0f >= unit->flashlight_grace_time)
			{
				unit->flashlight_grace_time = 0.0f;
			}
		}
		if (unit->parent_index != NONE || TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted) ||
			(!g_light_globals->is_switched_on && unit->flashlight_grace_time == 0.0f))
		{
			bit_vector_set(&unit->state_flags, 29, false);
		}
		if (unit->flashlight_brightness != 1.0f)
		{
			unit->flashlight_brightness += 1.0f / (real)unit_round(g_game_time_globals->ticks_per_second * 0.2f);
			if (unit->flashlight_brightness > 1.0f)
			{
				unit->flashlight_brightness = 1.0f;
			}
		}
	}
	else if (unit->flashlight_brightness != 0.0f)
	{
		unit->flashlight_brightness -= 1.0f / (real)unit_round(g_game_time_globals->ticks_per_second * 0.8f);
		if (0.0f > unit->flashlight_brightness)
		{
			unit->flashlight_brightness = 0.0f;
		}
	}
}

/* finds the vehicle's driver (+0x248) and gunner (+0x24c) among its
   riders, in two passes (plain seats, then seat groups whose rider is in
   place), recursing into ridden units; tells ai_vehicle_driver_changed when the driver
   changed */
// @retail 0xcc810
void __stdcall vehicle_update_driver_and_gunner(long vehicle_index)
{
	s_unit *vehicle = UNIT_GET(vehicle_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(vehicle);
	long old_driver_index = vehicle->driver_index;

	vehicle->driver_index = NONE;
	vehicle->gunner_index = NONE;
	if (TEST_FIELD_BIT((definition->unit.flags >> 26) & 1) && vehicle->parent_index != NONE && vehicle->actor_index == NONE &&
		(1 << ((byte *)g_object_headers->data)[(vehicle->parent_index & 0xffff) * 0xc + 3]) & 3)
	{
		vehicle->gunner_index = vehicle->parent_index;
	}
	for (long pass = 0; pass < 2; pass++)
	{
		s_unit *child;

		for (long child_index = vehicle->first_child_index; child_index != NONE; child_index = child->next_sibling_index)
		{
			child = UNIT_GET(child_index);
			if (!((1 << child->type) & 3))
			{
				continue;
			}
			short seat_index = child->parent_seat_index;
			if (seat_index != NONE)
			{
				s_unit_seat_definition *seats = UNIT_SEATS((byte *)definition);
				s_unit_seat_definition *seat = &seats[seat_index];
				dword flags = *(dword *)&seat->flags;
				bool grouped = (flags >> 11) & 1;

				if (!grouped || TEST_FIELD_BIT((flags >> 13) & 1))
				{
					bool driver = (flags >> 2) & 1;
					bool gunner = (flags >> 3) & 1;
					bool assign;

					if (TEST_FIELD_BIT((flags >> 18) & 1) && child->player_index != NONE)
					{
						gunner = true;
					}
					if (pass == 0)
					{
						assign = !grouped && !unit_action_active(child_index, 0x20);
					}
					else
					{
						assign = grouped && unit_action_active(child_index, 0x1f);
					}
					if (grouped)
					{
						short other_seat_index = *(short *)((byte *)seat + 0x3e);

						if (other_seat_index != NONE)
						{
							s_unit_seat_definition *other_seat = &seats[other_seat_index];

							if (TEST_FIELD_BIT(other_seat->flags.can_steer))
							{
								driver = true;
							}
							if (TEST_FIELD_BIT(other_seat->flags.controls_weapon))
							{
								gunner = true;
							}
						}
					}
					if (assign)
					{
						if (driver && !TEST_FIELD_BIT((vehicle->state_flags >> 1) & 1) && vehicle->driver_index == NONE)
						{
							vehicle->driver_index = child_index;
							if (gunner && vehicle->gunner_index == NONE)
							{
								vehicle->gunner_index = child_index;
							}
						}
						else if (gunner && (vehicle->gunner_index == NONE || vehicle->gunner_index == vehicle->driver_index))
						{
							vehicle->gunner_index = child_index;
						}
					}
				}
			}
			else if (TEST_FIELD_BIT((((s_unit_definition *)UNIT_DEFINITION_GET(child))->unit.flags >> 25) & 1) &&
				(vehicle->gunner_index == NONE || vehicle->gunner_index == vehicle->driver_index))
			{
				vehicle->gunner_index = child_index;
			}
			vehicle_update_driver_and_gunner(child_index);
		}
	}
	if (old_driver_index != vehicle->driver_index)
	{
		ai_vehicle_driver_changed(vehicle_index);
	}
}

/* plans a motion over a distance from a velocity: accelerate, coast and
   decelerate (by the acceleration) without passing the speed limit when
   one is given; negative distances are planned mirrored */
// @retail 0xc7300
void __stdcall unit_turn_motion_plan(real distance, real velocity, real speed_limit, real acceleration, s_unit_motion *motion)
{
	motion->position = distance;
	motion->velocity = velocity;
	motion->done = (real)fabs(distance) < 0.001f && (real)fabs(velocity) < 0.001f;
	if (motion->done)
	{
		motion->acceleration = 0.0f;
		motion->ramp_up_duration = 0.0f;
		motion->deceleration = 0.0f;
		motion->braking_duration = 0.0f;
		motion->coast_time = 0.0f;
		return;
	}
	real stop_time = (real)fabs(velocity) / acceleration;
	bool moving_away = velocity > 0.0f;
	if (0.0f > (stop_time * 0.5f) * velocity * 0.5f + distance)
	{
		unit_turn_motion_plan(0.0f - distance, 0.0f - velocity, speed_limit, acceleration, motion);
		motion->position *= -1.0f;
		motion->velocity *= -1.0f;
		motion->acceleration *= -1.0f;
		motion->deceleration *= -1.0f;
		return;
	}
	real stop_position = (velocity * 0.5f) * stop_time + distance;
	if (0.0f > stop_position)
	{
		real deceleration = velocity * velocity / (distance * 2.0f);

		motion->acceleration = 0.0f;
		motion->ramp_up_duration = 0.0f;
		motion->deceleration = deceleration;
		motion->braking_duration = 0.0f - velocity / deceleration;
		motion->coast_time = 0.0f;
		return;
	}
	real time;
	if (moving_away)
	{
		time = (real)sqrt(stop_position / acceleration);
	}
	else
	{
		real a = 0.0f - acceleration;
		real b = velocity * 2.0f;
		real discriminant = b * b - a * stop_position * 4.0f;
		real first = (0.0f - b - (real)sqrt(discriminant)) / (a * 2.0f);
		real second = ((real)sqrt(discriminant) - b) / (a * 2.0f);

		if (first >= 0.0f && (0.0f > second || second > first))
		{
			time = first;
		}
		else
		{
			time = 0.0f > second ? 0.0f : second;
		}
	}
	real peak;
	if (speed_limit > 0.0f)
	{
		real limit_time = moving_away ? speed_limit / acceleration : (velocity + speed_limit) / acceleration;

		if (0.0f > limit_time)
		{
			limit_time = 0.0f;
		}
		if (time > limit_time)
		{
			peak = limit_time;
		}
		else
		{
			peak = time;
		}
	}
	else
	{
		peak = time;
	}
	motion->acceleration = 0.0f - acceleration;
	motion->deceleration = acceleration;
	if (moving_away)
	{
		motion->ramp_up_duration = peak + stop_time;
		motion->braking_duration = peak;
	}
	else
	{
		motion->ramp_up_duration = peak;
		motion->braking_duration = peak + stop_time;
	}
	real coast;
	if (time > peak)
	{
		real speed = motion->acceleration * motion->ramp_up_duration + velocity;

		coast = ((time - peak) * speed * 2.0f - (time - peak) * (time - peak) * acceleration) / speed;
	}
	else
	{
		coast = 0.0f;
	}
	motion->coast_time = coast;
}

/* moves an object to a point (its own center by default) while the
   physics allow it: finds a clear spot near the target with its Havok
   component (made for the check when it has none, tried with a doubling
   radius), then places it there; without physics it just places it */
// @retail 0xc5460
bool __stdcall object_move_to_clear_spot(long object_index, long ignore_index, point3f const *position, point3f *result,
	real a5, real radius, bool a7)
{
	byte *header = (byte *)g_object_headers->data + (object_index & 0xffff) * 0xc;
	s_unit *object = ((s_unit_header *)header)->unit;
	bool moved = false;

	if (g_havok_components_enabled)
	{
		bool detached = *(short *)(header + 4) == NONE;
		bool had_component = object->havok_component_index != NONE;
		if (detached && !had_component)
		{
			object->havok_component_index = havok_component_new(object_index);
			havok_component_build_for_object(object->havok_component_index);
		}
		if (object->parent_index == NONE && object->havok_component_index != NONE)
		{
			s_havok_component *component = havok_component_get(object->havok_component_index);
			long rigid_body_index = havok_component_main_rigid_body_index_get(component);

			if (rigid_body_index != NONE)
			{
				s_location location;
				point3f center;
				point3f target;
				vector3f offset;
				point3f *root_point = 0;
				long root_index = NONE;
				point3f root_origin;

				object_get_world_position(object_index, &center);
				object_get_center_of_mass(object_index, &target);
				offset.i = target.x - center.x;
				offset.j = target.y - center.y;
				offset.k = target.z - center.z;
				target = position ? *position : center;
				if (object->player_index != NONE && ignore_index != NONE && ignore_index == object_get_root(ignore_index))
				{
					root_index = ignore_index;
					root_point = object_get_center_of_mass(ignore_index, &root_origin);
				}
				for (short attempt = 0; attempt < 3; attempt++)
				{
					if (component->havok_component_find_clear_position(&center, rigid_body_index, header[3] ? 0xc : 9, &target, &offset, &location, a5,
						radius, a7, root_point, root_index))
					{
						if (result)
						{
							*result = center;
						}
						moved = true;
						break;
					}
					radius *= 2.0f;
				}
				if (detached && !had_component)
				{
					if (*(short *)(header + 4) == NONE)
					{
						havok_component_delete(object->havok_component_index);
						object->havok_component_index = NONE;
					}
					else if (TEST_FIELD_BIT((object->rigid_body_flags >> 6) & 1))
					{
						havok_component_add_to_world(havok_component_get(object->havok_component_index));
					}
				}
				if (moved)
				{
					object_set_position_and_axes(object_index, &center, 0, 0, &location, false);
					object_set_physics_at_rest(object_index, false);
				}
			}
		}
	}
	else if (position)
	{
		object_set_position_and_axes(object_index, position, 0, 0, 0, false);
		if (result)
		{
			*result = *position;
		}
	}
	return moved;
}

#if GAME_BUILD
static void unit_direction_from_angles(vector3f *direction, double yaw, double pitch);
#else
static void unit_direction_from_angles(vector3f *direction, real yaw, real pitch);
#endif
vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v);
static void unit_vector_from_frame(vector3f *out, transform4x3f const *frame, vector3f const *v);
static void unit_vector_to_frame(vector3f *out, transform4x3f const *frame, vector3f const *v);

/* a vector's pitch */
static __forceinline real unit_vector_pitch(vector3f const *v)
{
	return (real)atan2(v->k, sqrt(v->j * v->j + v->i * v->i));
}

/* clamps a direction to the unit's yaw and pitch limits for aiming (or,
   when asked, for looking, relative to its aim) in its own frame; whether
   it changed */
// @retail 0xcba50
bool __stdcall unit_clamp_aim_direction(long unit_index, vector3f *direction, bool looking)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *state = (byte *)unit + unit->animation_control_offset;
	bool clamped = false;
	bool enabled;
	real const *limits;

	if (looking)
	{
		enabled = (state[0] >> 6) & 1;
		limits = (real const *)(state + 0x14);
	}
	else
	{
		enabled = (state[0] >> 5) & 1;
		limits = (real const *)(state + 4);
	}
	if (enabled)
	{
		vector3f up;
		vector3f forward;

		object_get_facing_in_world(unit_index, &forward, &up);
		if (looking)
		{
			vector3f left;

			forward = unit->aim_direction;
			cross3f(&up, &forward, &left);
			cross3f(&forward, &left, &up);
			if (vector3f_normalize_get_length(&up) == 0.0f)
			{
				vector3f_normalize_get_length(vector3f_get_any_perpendicular(&forward, &up));
			}
		}
		transform4x3f matrix;
		matrix4x3_from_position_and_axes(&matrix, g_real_math_origin3d, &forward, &up);
#if GAME_BUILD
		/* the order in which retail adds here: the last bit of a sum depends on it */
		forward.i = matrix.forward.k * direction->k + matrix.forward.j * direction->j + matrix.forward.i * direction->i;
		forward.j = matrix.left.k * direction->k + matrix.left.j * direction->j + matrix.left.i * direction->i;
		forward.k = matrix.up.k * direction->k + matrix.up.j * direction->j + matrix.up.i * direction->i;
#else
		unit_vector_to_frame(&forward, &matrix, direction);
#endif
		vector2f angles; /* the yaw in i, the pitch in j */

		angles.i = (real)atan2(forward.j, forward.i);
		angles.j = unit_vector_pitch(&forward);

		if (limits[0] > angles.i)
		{
			angles.i = limits[0];
			clamped = true;
		}
		else if (angles.i > limits[1])
		{
			angles.i = limits[1];
			clamped = true;
		}
		if (limits[2] > angles.j)
		{
			angles.j = limits[2];
			clamped = true;
		}
		else if (angles.j > limits[3])
		{
			angles.j = limits[3];
			clamped = true;
		}
		if (clamped)
		{
#if GAME_BUILD
			/* on the float unit in retail: only the three results are rounded. Rounded earlier, the direction can lie on
			   the other side of the limit when it is tested the next time. */
			double cosine = cos((double)angles.j);
			double forward_part = cos((double)angles.i) * cosine;
			double left_part = sin((double)angles.i) * cosine;
			double up_part = sin((double)angles.j);

			direction->i = (real)(matrix.up.i * up_part + matrix.left.i * left_part + matrix.forward.i * forward_part);
			direction->j = (real)(matrix.up.j * up_part + matrix.left.j * left_part + matrix.forward.j * forward_part);
			direction->k = (real)(matrix.up.k * up_part + matrix.left.k * left_part + matrix.forward.k * forward_part);
#else
			vector3f clamped_direction;

			unit_direction_from_angles(&clamped_direction, angles.i, angles.j);
			unit_vector_from_frame(direction, &matrix, &clamped_direction);
#endif
		}
	}
	return clamped;
}

/* where a unit's view or weapon is: its aim (when asked, the unit's own),
   a point projected onto the aim line from its center, moved by offsets
   along the aim and its left and up, then held clear of the world from
   its center; and its root object's velocity */
// Parameter order: retail's one caller sets aim (EAX) before point (ECX), so point is declared ahead of aim; and the
// first cross product reads world-up.k ahead of aim.i, which the compiler's operand ranking gives only with aim sixth
// from the end of the list (as seventh it ranks aim.i above world-up.k). The unit index leads, as in the file's other
// unit functions.
// @retail 0xc8290
void __stdcall unit_get_aim_origin(long unit_index, point3f *point, vector3f *aim, vector3f *velocity, real const *offsets,
	bool project, bool use_aim, bool clip)
{
	s_unit *unit = UNIT_GET(unit_index);
	point3f center;

	if (project || clip)
	{
		unit_get_eye_position(unit_index, &center);
	}
	if (use_aim)
	{
		*aim = unit->aim_direction;
	}
	if (project)
	{
		vector3f offset;

		vector3d_from_points3d(&center, point, &offset);
		vector3f_add_scaled((vector3f const *)&center, aim, dot3f(aim, &offset), (vector3f *)point);
	}
	if (offsets)
	{
		vector3f left;
		vector3f up;

		cross3f_staged(g_real_math_up3d, aim, &left);
		if (vector3f_normalize_get_length(&left) == 0.0f)
		{
			left = *g_real_math_left3d;
		}
		cross3f_staged(aim, &left, &up);
		vector3f_normalize_get_length(&up);
		vector3f_add_scaled((vector3f const *)point, aim, offsets[0], (vector3f *)point);
		vector3f_add_scaled((vector3f const *)point, &left, offsets[1], (vector3f *)point);
		vector3f_add_scaled((vector3f const *)point, &up, offsets[2], (vector3f *)point);
	}
	if (clip)
	{
		point3f clipped;
		long ignore_index = object_get_controlling_parent(unit_index);

		if (collision_move_point_until_blocked(&center, point, ignore_index, NONE, &clipped))
		{
			*point = clipped;
		}
	}
	long root_index = NONE;
	for (long index = unit_index; index != NONE; index = UNIT_GET(index)->parent_index)
	{
		root_index = index;
	}
	object_root_read_velocities(root_index, velocity, 0);
}

void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine); /* forced inline in src/biped_lunge_and_ragdoll.cpp */

/* the unit's wandering direction: its actor's (else the default vector)
   turned about the world's up by the angle +0x2d8, which drifts by a
   random turn rate (+0x2dc) kept away from its limits */
// @retail 0xd0080
void unit_get_wander_direction(long unit_index, vector3f *direction)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool from_actor = false;

	if (unit->actor_index != NONE && actor_get_movement_direction(unit->actor_index, direction))
	{
		from_actor = true;
	}
	else
	{
		*direction = *g_real_math_forward3d;
	}
	real high = 1.0f;
	real low = 1.0f;
	if (from_actor)
	{
		real above = 0.7853982f - unit->wander_angle;
		real below = unit->wander_angle + 0.7853982f;

		high = MIN(high, above * 4.2441316f);
		low = MIN(low, below * 4.2441316f);
	}
	real above = 6.2831855f - unit->wander_turn_rate;
	real below = unit->wander_turn_rate + 6.2831855f;

	high = MIN(high, above * 0.53051645f);
	low = MIN(low, below * 0.53051645f);
	real turn;
	if (low > high)
	{
		if (-1.0f > high)
		{
			turn = -0.62831855f;
		}
		else
		{
			turn = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -0.62831855f, MIN(1.0f, high) * 0.62831855f);
		}
	}
	else if (-1.0f > low)
	{
		turn = 0.62831855f;
	}
	else
	{
		turn = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, MIN(1.0f, low) * -0.62831855f, 0.62831855f);
	}
	real turn_rate = unit->wander_turn_rate + turn;
	unit->wander_turn_rate = turn_rate;
	unit->wander_angle += g_game_time_globals->rate * turn_rate;
	if (-3.1415927f > unit->wander_angle)
	{
		unit->wander_angle += 6.2831855f;
	}
	else if (unit->wander_angle > 3.1415927f)
	{
		unit->wander_angle -= 6.2831855f;
	}
	real sine = (real)sin(unit->wander_angle);
	real cosine = (real)cos(unit->wander_angle);

	rotate_direction(direction, g_real_math_up3d, sine, cosine);
}

/* the best seat for the unit to enter among the object's and its riders'
   seats (unit_collect_seats): one it can reach (vehicle_seat_is_in_reach) with an entry animation
   (unit_choose_seat_entry_animation) its animation graph has, ranked by vehicle_seat_can_take_unit's priority
   and then distance (non-driver seats count half again as far once a
   driver's seat is found) */
// @retail 0xc8bb0
void unit_find_best_seat(long unit_index, long vehicle_index, long *object_index, short *seat_index, short *priority,
	real *distance, bool *flag)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit *vehicle = UNIT_GET(vehicle_index);
	s_object_seat seats[0x40];
	short count = 0;

	unit_collect_seats(vehicle_index, seats, &count, 0x40);
	if (unit->player_index != NONE && TEST_FIELD_BIT((vehicle->state_flags >> 12) & 1))
	{
		return;
	}
	short entry_count = count;
	for (short i = 0; i < entry_count; i++)
	{
		s_object_seat *entry = &seats[i];
		long candidate_index = entry->object_index;
		s_unit *candidate = UNIT_GET(candidate_index);

		if (unit->player_index != NONE && TEST_FIELD_BIT((candidate->state_flags >> 12) & 1))
		{
			continue;
		}
		s_unit_seat_definition *definition = entry->definition;
		short seat = entry->seat_index;
		if (!(unit->player_index == NONE && !TEST_FIELD_BIT((*(dword *)&definition->flags >> 17) & 1) ||
			unit->player_index != NONE && !TEST_FIELD_BIT((*(dword *)&definition->flags >> 16) & 1)))
		{
			continue;
		}
		if (!vehicle_seat_is_in_reach(candidate_index, unit_index, seat))
		{
			continue;
		}
		point3f marker_position;
		point3f entry_position;
		if (unit_choose_seat_entry_animation(unit_index, seat, candidate_index, (long)&marker_position, (long)&entry_position) == NONE)
		{
			continue;
		}
		real dx = unit->bounds_center.x - entry_position.x;
		real dy = unit->bounds_center.y - entry_position.y;
		real dz = unit->bounds_center.z - entry_position.z;
		real entry_distance = (real)sqrt(dz * dz + dy * dy + dx * dx);
		dx = unit->bounds_center.x - marker_position.x;
		dy = unit->bounds_center.y - marker_position.y;
		dz = unit->bounds_center.z - marker_position.z;
		real marker_distance = (real)sqrt(dz * dz + dy * dy + dx * dx);
		real nearest = entry_distance > marker_distance ? marker_distance : entry_distance;

		if (TEST_FIELD_BIT((*(dword *)&definition->flags >> 9) & 1) && candidate->driver_index == NONE)
		{
			continue;
		}
		long label = definition->label;
		if (label == NONE || !animation_can_request_mode(UNIT_ANIMATION(UNIT_GET(unit_index)), label))
		{
			continue;
		}
		long blocker_index = NONE;
		bool blocked_by_driver = false;
		short rank;
		if (vehicle_seat_can_take_unit(unit_index, candidate_index, seat, &blocker_index, &blocked_by_driver))
		{
			rank = blocked_by_driver ? 3 : 2;
		}
		else
		{
			if (blocker_index == NONE)
			{
				continue;
			}
			s_unit *blocker = UNIT_GET(blocker_index);
			if (blocker->actor_index == NONE || !ai_unit_is_friendly_player(unit_index, blocker->actor_index, 0))
			{
				continue;
			}
			rank = 1;
		}
		if (rank <= 0)
		{
			continue;
		}
		bool driver = TEST_FIELD_BIT((*(dword *)&definition->flags >> 2) & 1);
		real scale = 1.0f;
		if (*flag && !driver)
		{
			scale = 1.5f;
		}
		if (*seat_index == NONE || rank > *priority || *distance > scale * nearest)
		{
			*object_index = candidate_index;
			*seat_index = seat;
			*priority = rank;
			*distance = nearest;
			*flag = driver;
		}
	}
}

/* one of the unit's four recent damage sources (+0x2f0, 0x10 bytes each) */
struct s_unit_damage_source
{
	long time;
	real amount;
	long object_index;
	long player_index;
};

#define UNIT_DAMAGE_SOURCES(unit) ((s_unit_damage_source *)((byte *)(unit) + 0x2f0))

/* records damage the unit took from a player or object (adding to its
   entry, else filling a free one or replacing the least recent of those
   but the largest); when asked, counts a hit from an ally against the
   unit or vehicle seat responsible (betrayal, reset after four seconds) */
// @retail 0xca700
void __stdcall unit_remember_attacker(long unit_index, real amount, short type, bool notify, long player_index, short team,
	long object_index, byte flag)
{
	s_unit *unit = UNIT_GET(unit_index);
	long now = g_game_time_globals->game_time;
	bool found = false;

	for (long i = 0; i < 4; i++)
	{
		if ((player_index != NONE && UNIT_DAMAGE_SOURCES(unit)[i].player_index == player_index) ||
			(object_index != NONE && UNIT_DAMAGE_SOURCES(unit)[i].object_index == object_index))
		{
			s_unit_damage_source *source = &UNIT_DAMAGE_SOURCES(unit)[i];
			real total = amount;

			total += source->amount;
			source->amount = total;
			UNIT_DAMAGE_SOURCES(unit)[i].time = now;
			unit->damage_codes[i] = flag;
			found = true;
		}
	}
	if (!found)
	{
		short slot = NONE;

		for (long i = 0; i < 4; i++)
		{
			if (UNIT_DAMAGE_SOURCES(unit)[i].time == NONE)
			{
				slot = (short)i;
				break;
			}
		}
		if (slot == NONE)
		{
			short largest = 0;

			for (long i = 1; i < 4; i++)
			{
				if (UNIT_DAMAGE_SOURCES(unit)[i].amount > UNIT_DAMAGE_SOURCES(unit)[largest].amount)
				{
					largest = (short)i;
				}
			}
			slot = NONE;
			for (long i = 0; i < 4; i++)
			{
				if (i != largest && (slot == NONE || (dword)UNIT_DAMAGE_SOURCES(unit)[i].time < (dword)UNIT_DAMAGE_SOURCES(unit)[slot].time))
				{
					slot = (short)i;
				}
			}
		}
		UNIT_DAMAGE_SOURCES(unit)[slot].object_index = object_index;
		UNIT_DAMAGE_SOURCES(unit)[slot].player_index = player_index;
		UNIT_DAMAGE_SOURCES(unit)[slot].amount = amount;
		UNIT_DAMAGE_SOURCES(unit)[slot].time = now;
		unit->damage_codes[slot] = flag;
	}
	if (!notify || team == NONE || !game_is_team_hostile(unit->team, team))
	{
		return;
	}
	long responsible_index = NONE;
	s_unit *responsible = 0;
	byte *player = datum_get_inlined(g_player_records, player_index);
	if (player && *(long *)(player + 0x2c) != NONE)
	{
		responsible_index = *(long *)(player + 0x2c);
		responsible = UNIT_GET(*(long *)(player + 0x2c));
	}
	if (!responsible)
	{
		responsible_index = object_index;
		responsible = (s_unit *)object_try_get(object_index, 3);
		if (!responsible)
		{
			return;
		}
	}
	if (type == 9)
	{
		if (responsible->driver_index != NONE)
		{
			responsible_index = responsible->driver_index;
			responsible = UNIT_GET(responsible->driver_index);
		}
	}
	else if (responsible->gunner_index != NONE)
	{
		responsible_index = responsible->gunner_index;
		responsible = UNIT_GET(responsible->gunner_index);
	}
	if (TEST_FIELD_BIT(((s_unit_flags_10a_view *)&responsible->vitality_flags)->body_depleted))
	{
		return;
	}
	long last = responsible->last_enemy_kill_time;
	now = g_game_time_globals->game_time;
	if (last == NONE || (now - last) * g_game_time_globals->rate > 4.0f)
	{
		responsible->recent_enemy_kill_count = 0;
	}
	responsible->recent_enemy_kill_count++;
	responsible->last_enemy_kill_time = now;
	if (g_ai_shared_state->active &&
		responsible->recent_enemy_kill_count >= (short)(UNIT_GET(responsible_index)->player_index != NONE ? 5 : 3))
	{
		responsible->recent_enemy_kill_count = 0;
	}
}

/* the unit's seat acceleration: from where its camera sits (unit_get_acceleration_frame) this
   tick and the last, in the camera's frame scaled by its data; sets flag
   25 (and, seated, flag 26) when it passes the data's limits; then eases
   the smoothed copy at +0x288 toward it */
// @retail 0xce0c0
void unit_update_ride_acceleration(long unit_index)
{
	s_unit *unit = unit_at_masked_index(unit_index);
	transform4x3f matrix;
	s_unit_camera_data camera;

	bit_vector_set(&unit->state_flags, 26, false);
	bit_vector_set(&unit->state_flags, 25, false);
	bool still = TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted) &&
		(unit_at_masked_index(unit_index)->type != 0 || !biped_is_airborne(unit_index));
	if (unit_get_acceleration_frame(unit_index, &matrix, &camera) && !still)
	{
		real ticks = g_game_time_globals->ticks_per_second;
		vector3f velocity;
		vector3f acceleration;
		vector3f left;

		cross3f_staged(&matrix.up, &matrix.forward, &left);
		velocity.i = (matrix.position.x - unit->previous_ride_position.x) * ticks;
		velocity.j = (matrix.position.y - unit->previous_ride_position.y) * ticks;
		velocity.k = (matrix.position.z - unit->previous_ride_position.z) * ticks;
		acceleration.i = (velocity.i - unit->previous_ride_velocity.i) * ticks;
		acceleration.j = (velocity.j - unit->previous_ride_velocity.j) * ticks;
		acceleration.k = (velocity.k - unit->previous_ride_velocity.k) * ticks;
		unit->local_ride_acceleration.i = dot3f(&matrix.forward, &acceleration) * camera.forward_acceleration_scale;
		unit->local_ride_acceleration.j = dot3f(&left, &acceleration) * camera.sideways_acceleration_scale;
		unit->local_ride_acceleration.k = dot3f(&matrix.up, &acceleration) * camera.vertical_acceleration_scale;
		real forward = (real)fabs(unit->local_ride_acceleration.i);
		real sideways = (real)fabs(unit->local_ride_acceleration.j);
		real vertical = (real)fabs(unit->local_ride_acceleration.k);
		real limit = camera.action_limit;

		if (limit > 0.0f && (forward > limit || sideways > limit || vertical > limit))
		{
			bit_vector_set(&unit->state_flags, 25, true);
		}
		limit = camera.attach_limit;
		if (limit > 0.0f && unit->parent_index != NONE && unit->parent_seat_index != NONE &&
			(g_current_game_options->state != 2 || !game_is_distributed_client()) &&
			(forward > limit || sideways > limit || vertical > limit))
		{
			bit_vector_set(&unit->state_flags, 26, true);
		}
		unit->previous_ride_position = matrix.position;
		unit->previous_ride_velocity = velocity;
	}
	else
	{
		unit->local_ride_acceleration.k = 0.0f;
		unit->local_ride_acceleration.j = 0.0f;
		unit->local_ride_acceleration.i = 0.0f;
	}
	real keep = 0.7f;
	real take = 0.3f;
	if (TEST_FIELD_BIT((unit->state_flags >> 28) & 1))
	{
		keep = 0.95f;
		take = 0.05f;
		bit_vector_set(&unit->state_flags, 28, false);
	}
	unit->smoothed_ride_acceleration.i = unit->smoothed_ride_acceleration.i * keep + unit->local_ride_acceleration.i * take;
	unit->smoothed_ride_acceleration.j = take * unit->local_ride_acceleration.j + keep * unit->smoothed_ride_acceleration.j;
	unit->smoothed_ride_acceleration.k = unit->smoothed_ride_acceleration.k * keep + unit->local_ride_acceleration.k * take;
}

/* outside mode 4, damages around the unit by type: 1 and 2 use the
   definition's +0x180 and +0x188; otherwise its +0x168, an actor's
   override, a seat group's +0x170 or the weapon's +0x190; from its
   marker 0x500000a (type 0, when clear of the world), slightly above its
   center (type 1) or its center; then plays the impact sounds of what it
   hit */
// @retail 0xcf040
void unit_cause_area_damage(long unit_index, short type)
{
	/* a volatile read of the mode: retail loads it into a register first, which sets the operand order
	   of the unit lookup below */
	char mode = *(char volatile *)&g_current_game_options->mode;

	if (mode == 4)
	{
		return;
	}
	s_unit *unit = UNIT_GET(unit_index);
	byte *definition = UNIT_DEFINITION_GET(unit);
	long damage_definition_index;

	switch (type)
	{
	case 1:
		damage_definition_index = *(long *)(definition + 0x180);
		break;
	case 2:
		damage_definition_index = *(long *)(definition + 0x188);
		break;
	default:
		damage_definition_index = *(long *)(definition + 0x168);
		if (unit->actor_index != NONE)
		{
			byte *actor_definition = (byte *)actor_get_current_weapon_settings(unit->actor_index);

			if (actor_definition && *(long *)(actor_definition + 0xc8) != NONE)
			{
				damage_definition_index = *(long *)(actor_definition + 0xc8);
			}
		}
		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			s_unit_seat_definition *seat =
				&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index];

			if (TEST_FIELD_BIT((*(dword *)&seat->flags >> 11) & 1))
			{
				damage_definition_index = *(long *)(definition + 0x170);
			}
		}
		else
		{
			long weapon_index = unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->current_weapon_index);

			if (weapon_index != NONE)
			{
				byte *weapon_tag_bytes = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));

				if (TEST_FIELD_BIT((*(dword *)(weapon_tag_bytes + 0x12c) >> 15) & 1))
				{
					damage_definition_index = *(long *)(weapon_tag_bytes + 0x190);
				}
			}
		}
		break;
	}
	if (damage_definition_index == NONE)
	{
		return;
	}
	vector3f forward = unit->forward;
	point3f point;
	switch (type)
	{
	case 1:
		object_get_world_position(unit_index, &point);
		point.x += g_real_math_up3d->i * 0.1f;
		point.y += g_real_math_up3d->j * 0.1f;
		point.z += g_real_math_up3d->k * 0.1f;
		break;
	case 0:
	{
		s_object_marker marker;

		if (object_find_markers(unit_index, 0x500000a, &marker, 1, false) == 1)
		{
			byte collision[0x5c];

			point = marker.matrix.position;
			forward = marker.matrix.forward;
			*(short *)(collision + 0x24) = NONE;
			if (collision_trace_between_points(0x3480000f, &unit->bounds_center, &point, unit_index, NONE,
				(s_collision_test_result *)collision))
			{
				point = unit->bounds_center;
			}
			break;
		}
	}
	/* fall through */
	default:
		point = unit->bounds_center;
		break;
	}
	{
		s_damage_event damage;

		damage.material_index = NONE;
		damage_event_initialize(&damage, damage_definition_index);
		object_get_root_location(unit_index, (s_location *)&damage.leaf_index);
		object_get_damage_owner(unit_index, &damage.owner);
		damage.position = point;
		damage.origin = unit->bounds_center;
		*(byte *)&damage.attack_category = 3;
		damage.ignored_object_index = unit_index;
		damage.cone_direction = forward;
		long hit_index = damage_apply_in_radius(&damage, unit_index);
		if (hit_index != NONE)
		{
			short material_type;

			damage.material_index = *object_resolve_damage_material(hit_index, &material_type);
		}
		long material_index = *(long *)&damage.material_index;
		if (global_material_get_by_index(c_surface_material_index((short)material_index)))
		{
			unit_play_melee_impact_sounds(unit_index, damage_definition_index, c_surface_material_index((short)material_index), &point, g_real_math_up3d);
		}
	}
}

/* whether the unit may enter the vehicle's seat: not its own, allowed for
   players or AIs (bits 16, 17), its weapons fit (bits 2, 3), the seat
   free, its seat group's partner friendly and willing, no enemy riding
   (outside state 2), and for players a clear line to the vehicle; also
   the seat's occupant and whether the seat is grouped */
// @coldspear (#104, 2026-10-30): the remaining difference is the order of an address's two registers on a byte array
// @retail 0xc92c0
bool __stdcall vehicle_seat_can_take_unit(long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *grouped)
{
	s_unit *vehicle = UNIT_GET(vehicle_index);
	s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(vehicle))[seat_index];
	s_unit *unit = UNIT_GET(unit_index);
	bool occupied = false;
	long occupant_index = NONE;
	bool result = true;
	bool group = TEST_FIELD_BIT((*(dword *)&seat->flags >> 11) & 1);
	long other_seat_index = group ? *(short *)((byte *)seat + 0x3e) : NONE;
	bool partner_friendly = false;
	bool partner_willing = false;
	bool enemy_aboard = false;

	if (unit_index == vehicle_index)
	{
		result = false;
	}
	if (unit->player_index != NONE && TEST_FIELD_BIT((vehicle->state_flags >> 12) & 1))
	{
		result = false;
	}
	if (unit->player_index == NONE && TEST_FIELD_BIT((*(dword *)&seat->flags >> 17) & 1))
	{
		result = false;
	}
	if (unit->player_index != NONE && TEST_FIELD_BIT((*(dword *)&seat->flags >> 16) & 1))
	{
		result = false;
	}
	s_object_child_iterator iterator;
	unit_rider_iterator_begin(&iterator, vehicle_index);
	while (unit_rider_iterator_next(&iterator))
	{
		s_unit *rider = UNIT_GET(iterator.child_index);

		if (iterator.child_short == seat_index && iterator.child_value == vehicle_index)
		{
			occupied = true;
			occupant_index = iterator.child_index;
		}
		else if (group && rider->parent_seat_index == other_seat_index && iterator.child_value == vehicle_index)
		{
			if (!game_is_team_hostile(unit->team, rider->team))
			{
				partner_friendly = false;
			}
			else
			{
				partner_friendly = true;
				partner_willing = unit->actor_index == NONE && vehicle_seat_is_being_boarded(vehicle_index, (short)other_seat_index);
			}
		}
		else if (rider->parent_seat_index != NONE && unit->team != NONE &&
			game_is_team_hostile(unit->team, rider->team))
		{
			enemy_aboard = true;
		}
	}
	s_record_pool *unit_pool = g_object_headers;

	for (long hand = 0; hand < 2; hand++)
	{
		short index = (&((s_unit_header *)unit_pool->data)[unit_index & 0xffff].unit->current_weapon_index)[hand];

		if (index != NONE)
		{
			long weapon_index = ((s_unit_header *)unit_pool->data)[unit_index & 0xffff].unit->weapon_object_indices[index];

			if (weapon_index != NONE &&
				((TEST_FIELD_BIT((*(dword *)&seat->flags >> 2) & 1) && weapon_prevents_driver_seat(weapon_index)) || (TEST_FIELD_BIT((*(dword *)&seat->flags >> 3) & 1) && weapon_prevents_gunner_seat(weapon_index))))
			{
				result = false;
			}
		}
	}
	if (result)
	{
		if (!group)
		{
			if (occupied || (enemy_aboard && g_current_game_options->state != 2))
			{
				result = false;
			}
		}
		else if (occupied)
		{
			result = false;
		}
		else if (other_seat_index == NONE)
		{
			if (TEST_FIELD_BIT((*(dword *)&seat->flags >> 14) & 1) && !enemy_aboard)
			{
				result = false;
			}
		}
		else if (!partner_friendly || partner_willing)
		{
			result = false;
		}
	}
	if (blocker_index)
	{
		*blocker_index = occupant_index;
	}
	if (grouped)
	{
		*grouped = group;
	}
	if (result && unit->player_index != NONE)
	{
		long index = vehicle_index;
		long root_index = NONE;
		if (vehicle_index != NONE)
		{
			do
			{
				root_index = index;
				index = UNIT_GET(index)->parent_index;
			} while (index != NONE);
		}
		point3f origin;
		point3f target;
		vector3f direction;
		byte collision[0x5c];

		*(short *)(collision + 0x24) = NONE;
		object_get_center_of_mass(unit_index, &origin);
		object_get_center_of_mass(root_index, &target);
		direction.i = target.x - origin.x;
		direction.j = target.y - origin.y;
		direction.k = target.z - origin.z;
		if (collision_trace_line(0x80080d, &origin, &direction, unit_index, vehicle_index,
			(s_collision_test_result *)collision))
		{
			result = false;
		}
	}
	return result;
}

/* the unit object type's creation callback: resets the unit's fields,
   allocates its three state blocks (+0x33c, +0x340, +0x344; out of memory
   otherwise), takes its team from the creation data (in campaign, the
   definition's when unset), starts its animation and finds its two
   animation graph entries */
// The result is set from the animation test and then from the three allocations, as the type's
// sibling creation callback creature_create does; the two entry reads share one header offset.
// @retail 0xc4410
bool __stdcall unit_on_creation(long unit_index, void const *creation, bool *out_of_memory)
{
	byte const *data = (byte const *)creation;
	long header_offset = (unit_index & 0xffff) * sizeof(s_unit_header);
	s_unit *unit = ((s_unit_header *)((byte *)g_object_headers->data + header_offset))->unit;
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);

	unit->equipment_index = NONE;
	memset(unit->weapon_object_indices, 0xff, sizeof(unit->weapon_object_indices));
	unit->weapon_selection_version = 0;
	unit->weapon_set_version = 0;
	unit->next_weapon_index = NONE;
	unit->current_weapon_index = NONE;
	unit->desired_secondary_slot = NONE;
	unit->desired_primary_slot = NONE;
	unit->current_grenade_index = NONE;
	unit->next_grenade_index = NONE;
	unit->current_magnification_step = NONE;
	unit->desired_zoom_level = NONE;
	unit->player_index = NONE;
	unit->previous_player_index = NONE;
	unit->actor_index = NONE;
	unit->actor_slot_index = NONE;
	unit->parent_seat_index = NONE;
	unit->driver_index = NONE;
	unit->gunner_index = NONE;
	unit->replicated_parent_index = NONE;
	unit->replicated_seat_index = NONE;
	unit->replicated_player_index = NONE;
	unit->replicated_actor_index = NONE;
	unit->forced_button_ticks = 0;
	unit->pending_damage_category = 0;
	unit->damage_report_delay_ticks = 0;
	unit->peak_recent_damage = 0.0f;
	unit->pending_attacker_index = NONE;
	unit->death_time = NONE;
	unit->unknown250 = NONE;
	unit->unknown254 = NONE;
	unit->seat_impulse_ticks = 0;
	unit->unknown25a = NONE;
	unit->death_delay_ticks = 0;
	unit->unknown2d4 = NONE;
	unit->recent_enemy_kill_count = 0;
	unit->last_enemy_kill_time = NONE;
	unit->first_eye_node_index = NONE;
	unit->second_eye_node_index = NONE;
	unit->boost_cycle_time = 0.0f;
	unit->boost_cooldown_time = 0.0f;
	unit_state_tail_clear(&unit->aim_target);
	for (dword i = 0; i < 4; i++)
	{
		UNIT_DAMAGE_SOURCES(unit)[i].time = NONE;
		UNIT_DAMAGE_SOURCES(unit)[i].amount = 0.0f;
		UNIT_DAMAGE_SOURCES(unit)[i].object_index = NONE;
		UNIT_DAMAGE_SOURCES(unit)[i].player_index = NONE;
		unit->damage_codes[i] = 0;
	}
	bool result;
	if (((s_unit_header *)((byte *)g_object_headers->data + header_offset))->unit->animation_offset != NONE)
		result = true;
	else
		result = false;
	if (result)
	{
		result = object_memory_append(unit_index, 0x33c, 0x124, 0) && object_memory_append(unit_index, 0x340, 0x58, 0) &&
			object_memory_append(unit_index, 0x344, 0x44, 0);
		if (result)
		{
			unit = UNIT_GET(unit_index);
			byte *state = (byte *)unit + unit->actions_offset;
			*(long *)(state + 0x10) = NONE;
			*(short *)(state + 0x14) = NONE;
			*(long *)(state + 0x18) = NONE;
			*(long *)(state + 0x2c) = NONE;
			*(long *)((byte *)unit + unit->animation_control_offset + 0x2c) = NONE;
			unit_animation_reset(unit_index);
			byte *weapon_state = (byte *)unit + unit->dialogue_offset;
			*(long *)weapon_state = NONE;
			*(long *)(weapon_state + 0x44) = NONE;
			unit_dialogue_choose_definition(unit_index, *(long *)(data + 0xc));
			*(vector3f *)&unit->look_direction = unit->forward;
			unit->look_goal = unit->forward;
			unit->aim_direction = unit->forward;
			unit->aim_goal = unit->forward;
			unit->facing_goal = unit->forward;
			unit->stance_name = 0x6000086;
			short grenade_type = definition->unit.grenade_type;
			if (grenade_type >= 0 && grenade_type < 2 && definition->unit.grenade_count >= 0)
			{
				unit->grenade_counts[grenade_type] = (char)definition->unit.grenade_count;
			}
			unit->object_flags |= 0x1000;
			unit->team = *(short *)(data + 0x64);
			if (g_current_game_options->state == 1 && (unit->team == 0 || unit->team == NONE))
			{
				unit->team = definition->unit.default_team;
			}
			unit_animation_base_change(unit_index, 0x7000001, 0x7000101, 0x7000101, 0x7000001, 0.0f, false, 2);
			long first_index = NONE;
			if (definition->object.model_tag_index != NONE)
			{
				byte *graph = g_tag_instances[definition->object.model_tag_index & 0xffff].bytes;

				for (long i = 0; i < *(long *)(graph + 0x78); i++)
				{
					if (*(long *)(*(byte **)(graph + 0x7c) + i * 0x5c) == 0x80001a2)
					{
						first_index = i;
						break;
					}
				}
			}
			unit->first_eye_node_index = (char)first_index;
			long second_index = NONE;
			if (definition->object.model_tag_index != NONE)
			{
				byte *graph = g_tag_instances[definition->object.model_tag_index & 0xffff].bytes;

				for (long i = 0; i < *(long *)(graph + 0x78); i++)
				{
					if (*(long *)(*(byte **)(graph + 0x7c) + i * 0x5c) == 0x90001a3)
					{
						second_index = i;
						break;
					}
				}
			}
			unit->second_eye_node_index = (char)second_index;
		}
		else
		{
			*out_of_memory = true;
		}
	}
	return result;
}

/* gives the unit a weapon (unless it is held or flagged, or the unit may
   not ready it) by mode: 0 and 1 into a free slot (1 readies it), 2 after
   dropping all, 3 and 4 into the first hand after lowering the second
   (4 also changing weapons), 5 to 7 into the second hand beside a
   matching first (6 lowering it first, 7 readying it); tells the player
   code */
// @retail 0xcd0c0
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode)
{
	s_unit *weapon = UNIT_GET(weapon_index);
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;
	bool ready;
	short hand;

	bool held = TEST_FIELD_BIT((weapon->object_flags >> 7) & 1);
	if (held)
	{
		goto done;
	}
	bool flagged = TEST_FIELD_BIT(*((byte *)weapon + 0x12c) & 1);
	if (flagged)
	{
		goto done;
	}
	if (!unit_can_ready_weapon(unit_index, NONE, weapon_index))
	{
		goto done;
	}
	ready = true;
	if (mode == 2)
	{
		unit_strip_weapons(unit_index);
	}
	else
	{
		if (mode == 3 || mode == 4)
		{
			long second_index = unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->next_weapon_index);

			if (second_index != NONE && (!weapon_can_dual_wield(weapon_index) || !weapon_can_dual_wield(second_index)))
			{
				bool hands[4];

				if (!unit_get_weapon_pickup_options(unit_index, second_index, hands) || !hands[1] || !unit_put_away_hand_weapon(unit_index, 1, true))
				{
					unit_request_by_type(unit_index, 0x13);
				}
			}
			if (mode == 4)
			{
				if (unit_find_unused_weapon(unit_index) != NONE)
				{
					s_unit_request request;

					memset(&request, 0, sizeof(request));
					request.type = 9;
					request.playback_options.animation_variant = true;
					ready = unit_request_dispatch(unit_index, &request);
				}
				else if (second_index != NONE)
				{
					ready = unit_put_away_hand_weapon(unit_index, 0, true);
				}
				else
				{
					ready = unit_request_by_type(unit_index, 9);
				}
			}
		}
		else if (mode == 5 || mode == 6 || mode == 7)
		{
			long first_index = unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->current_weapon_index);

			if (first_index == NONE || !weapon_can_dual_wield(first_index) || !weapon_can_dual_wield(weapon_index))
			{
				goto done;
			}
			ready = true;
			if (mode == 6)
			{
				s_unit_request request;

				memset(&request, 0, sizeof(request));
				request.type = 0x13;
				request.playback_options.animation_variant = true;
				ready = unit_request_dispatch(unit_index, &request);
			}
		}
		if (!ready)
		{
			goto done;
		}
	}
	hand = mode == 5 || mode == 6 || mode == 7;
	if (!ready)
	{
		goto done;
	}
	bool hands[4];
	if (!unit_get_weapon_pickup_options(unit_index, weapon_index, hands) || !hands[hand])
	{
		goto done;
	}
	short slot_index = unit_find_empty_weapon_slot(unit_index);
	if (slot_index == NONE)
	{
		goto done;
	}
	if (weapon->parent_index != NONE)
	{
		object_detach_from_parent(weapon_index);
	}
	unit_set_slot_weapon(slot_index, weapon_index, NONE, unit_index);
	switch (mode)
	{
	case 0:
	case 1:
		unit->desired_primary_slot = unit_find_next_weapon_slot(unit_index, NONE, unit->current_weapon_index, 0);
		if (mode == 1 && unit->desired_primary_slot == slot_index)
		{
			s_unit_request request;

			memset(&request, 0, sizeof(request));
			request.type = 8;
			request.playback_options.animation_variant = true;
			request.playback_options.should_hold_animation = true;
			unit_request_dispatch(unit_index, &request);
		}
		break;
	case 2:
	case 3:
	case 4:
		unit->desired_primary_slot = slot_index;
		unit_request_by_type(unit_index, 8);
		break;
	case 5:
	case 6:
		unit->desired_secondary_slot = slot_index;
		unit_request_by_type(unit_index, 0x12);
		break;
	case 7:
		s_unit_request request;

		unit->desired_secondary_slot = slot_index;
		memset(&request, 0, sizeof(request));
		request.type = 0x12;
		request.playback_options.animation_variant = true;
		request.playback_options.should_hold_animation = true;
		unit_request_dispatch(unit_index, &request);
		break;
	default:
		__assume(0);
	}
	if (unit->player_index != NONE)
	{
		player_reset_weapon_selection(unit->player_index);
	}
	if (mode != 1 && mode != 7)
	{
		simulation_event_send_pickup_weapon(unit_index, weapon->definition_index);
	}
	result = true;
done:
	return result;
}

/* the unit's death by a damage type, from a direction: picks the side it
   fell toward (front, back, left, right), plays its death (unit_animation_play_hit_reaction) and,
   from type 3, sets its ragdoll timer +0x1f5, its flags and (when the
   death had no animation) its deadness; a free biped turns to face it */
// @retail 0xc98a0
bool __stdcall unit_play_damage_reaction(long unit_index, long type, short value, point2f const *direction)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	real angle = 0.0f;
	bool turn = false;
	bool flag = false;
	point2f facing;
	point2f toward;

	if (direction)
	{
		toward = *direction;
		facing = *(point2f const *)&unit->forward;
		if (planar_normalize((vector2f *)&toward) > 0.0f && normalize2d(&facing) > 0.0f)
		{
			angle = vector2f_signed_angle_between((vector2f const *)&toward, (vector2f const *)&facing);
			bool facing_fixed = TEST_FIELD_BIT((definition->unit.flags >> 9) & 1);
			if (!facing_fixed)
			{
				if (unit->type == 0 && unit->parent_index == NONE)
				{
					if (unit_action_get_pose_mode(unit_index).value == NONE)
					{
						facing = toward;
						turn = true;
					}
				}
			}
		}
	}
	short side;
	real magnitude = (real)fabs(angle);
	if (0.7853982f > magnitude)
	{
		side = 3;
	}
	else if (magnitude > 2.159845f)
	{
		side = 0;
	}
	else
	{
		side = angle > 0.0f ? 1 : 2;
	}
	if (g_current_game_options->state == 2 && value == 2)
	{
		if (type == 7)
		{
			side = 1;
		}
	}
	else if (value == NONE)
	{
		value = 0;
	}
	bool animated = unit_animation_play_hit_reaction(unit_index, type, side, value, &flag, &side, &value);
	if (!animated && type < 3)
	{
		return false;
	}
	word *state = (word *)((byte *)unit + unit->animation_control_offset);
	if (flag)
	{
		object_blend_node_orientations(unit_index, 0.1335f);
		*state |= 1;
	}
	if (type >= 3)
	{
		long first_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);
		long second_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->next_weapon_index);

		if (flag && type != 6 && (first_index == NONE || !weapon_cannot_be_put_away(first_index)) &&
			(second_index == NONE || !weapon_cannot_be_put_away(second_index)))
		{
			real time = unit_animation_get_event_time(unit_index);

			if (!(time >= 0.0f))
			{
				real duration;
				unit_animation_get_elapsed_time(unit_index, &duration);
				time = random_real_between(&g_random_seeds->deterministic_seed, 0, 0, duration * 0.25f, duration * 0.75f);
			}
			unit->weapon_drop_ticks = unit_round(g_game_time_globals->ticks_per_second * time);
			unit->weapon_drop_ticks = unit->weapon_drop_ticks > 1 ? unit->weapon_drop_ticks : 1;
		}
		else
		{
			unit->weapon_drop_ticks = 0;
		}
		word_flags_set(state, 3, side == 3);
		if (!animated)
		{
			s_unit_animation *animation = UNIT_ANIMATION(unit);
			animation->flags |= 1;
			*state |= 4;
			bool dies_unanimated = TEST_FIELD_BIT((definition->unit.flags >> 1) & 1);
			if (dies_unanimated)
			{
				if (!simulation_object_is_client_copy(unit_index))
				{
					damage_destroy_object(unit_index);
				}
			}
		}
	}
	if (turn)
	{
		point2f face;

		switch (side)
		{
		case 3:
			face = facing;
			break;
		case 0:
			face.x = 0.0f - facing.x;
			face.y = 0.0f - facing.y;
			break;
		case 1:
			face.x = 0.0f - facing.y;
			face.y = facing.x;
			break;
		case 2:
			face.x = facing.y;
			face.y = 0.0f - facing.x;
			break;
		default:
			__assume(0);
			break;
		}
		unit_action_set_horizontal_facing(unit_index, &face);
	}
	return false;
}

/* the unit dies: the biped's death (biped_on_death), its player and actor let
   go, its weapons and grenades dropped, it leaves its seat, its requests
   end (unless a ragdoll timer runs, when forced) and its actions stop */
// @retail 0xcaa60
void __stdcall unit_on_death(long unit_index, long object_index, point3f const *point, bool knocked, bool force)
{
	s_unit *unit = UNIT_GET(unit_index);

	if ((1 << unit->type) & 1)
	{
		biped_on_death(unit_index, object_index, point, knocked);
	}
	if (unit->player_index != NONE)
	{
		unit->state_flags &= ~0x20000000;
		unit->flashlight_brightness = 0.0f;
		unit->camouflage_state = 0;
		unit->camouflage_ticks = 0;
	}
	object_list_update(unit_index, true, g_game_time_globals->ticks_per_second * 10);
	long player_index = unit->player_index;
	if (player_index != NONE)
	{
		byte *player = (byte *)g_player_records->data + (player_index & 0xffff) * 0x21c;

		*(long *)(player + 0x30) = *(long *)(player + 0x2c);
		/* the player lets go of its unit: retail passes NONE in ebx */
		player_set_unit(player_index, NONE);
		players_update_dead_flags();
	}
	if (unit->actor_slot_index != NONE)
	{
		simulation_unit_release_actor_slot(unit_index);
	}
	long actor_index = unit->actor_index;
	if (actor_index != NONE)
	{
		unit->unknown25a = *(short *)((byte *)g_actors->data + (actor_index & 0xffff) * 0x888 + 0x30);
		actor_remove_and_adjust_drops(actor_index);
		unit->actor_index = NONE;
	}
	unit->death_time = g_game_time_globals->game_time;
	bit_vector_set(&unit->state_flags, 1, false);
	unit_end_active_camouflage(unit_index, 1.0f);
	unit->input_buttons = 0;
	s_unit *again = UNIT_GET(unit_index);
	byte *weapon_block = (byte *)again + again->dialogue_offset;
	if (*(short *)(weapon_block + 0xc) > 0 && *(short *)(weapon_block + 0xc) < 0xf)
	{
		unit_dialogue_stop(unit_index);
	}
	for (long hand = 0; hand < 2; hand++)
	{
		if ((&unit->current_weapon_index)[hand] != NONE)
		{
			s_weapon_control_flags flags;

			flags.bits = 0;
			weapon_set_control_input(unit_inventory_weapon_index(unit_index, (&UNIT_GET(unit_index)->current_weapon_index)[hand]), flags, 0.0f);
		}
	}
	bit_vector_set(&UNIT_GET(unit_index)->state_flags, 21, false);
	if (unit->parent_index != NONE)
	{
		if (unit->parent_seat_index != NONE)
		{
			s_unit_request request;

			memset(&request, 0, sizeof(request));
			request.type = 0x1e;
			unit_request_dispatch(unit_index, &request);
		}
		else
		{
			unit_push_off_parent(unit_index);
		}
	}
	unit_drop_holstered_weapons(unit_index);
	s_unit *holder = UNIT_GET(unit_index);
	if (holder->equipment_index != NONE && g_current_game_options->mode != 4)
	{
		unit_discard_object(unit_index, holder->equipment_index, 0);
		holder->equipment_index = NONE;
	}
	unit_scatter_grenades(unit_index);
	if (!unit->weapon_drop_ticks || force)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x13;
		unit_request_dispatch(unit_index, &request);
		memset(&request, 0, sizeof(request));
		request.type = 9;
		unit_request_dispatch(unit_index, &request);
	}
	byte *state = (byte *)UNIT_GET(unit_index) + UNIT_GET(unit_index)->actions_offset;
	if (g_unit_request_definition_table[0x1a]->interrupted)
	{
		g_unit_request_definition_table[0x1a]->interrupted(unit_index, 0x1a);
	}
	*(dword *)(state + 4) &= ~0x4000000;
	state = (byte *)UNIT_GET(unit_index) + UNIT_GET(unit_index)->actions_offset;
	if (g_unit_request_definition_table[0x1b]->interrupted)
	{
		g_unit_request_definition_table[0x1b]->interrupted(unit_index, 0x1b);
	}
	*(dword *)(state + 4) &= ~0x8000000;
	state = (byte *)UNIT_GET(unit_index) + UNIT_GET(unit_index)->actions_offset;
	if (g_unit_request_definition_table[0x16]->interrupted)
	{
		g_unit_request_definition_table[0x16]->interrupted(unit_index, 0x16);
	}
	*(dword *)(state + 4) &= ~0x400000;
	unit_animation_stop_overlays(unit_index);
}

/* the engine object's vtable as far as the weapon pickup check reads it */
class c_unit_engine_view
{
public:
	virtual void v00() = 0;
	virtual void v01() = 0;
	virtual void v02() = 0;
	virtual void v03() = 0;
	virtual void v04() = 0;
	virtual void v05() = 0;
	virtual void v06() = 0;
	virtual void v07() = 0;
	virtual void v08() = 0;
	virtual void v09() = 0;
	virtual void v10() = 0;
	virtual void v11() = 0;
	virtual void v12() = 0;
	virtual void v13() = 0;
	virtual void v14() = 0;
	virtual void v15() = 0;
	virtual bool may_pick_up_weapon(long player_index, long weapon_index) = 0;
};

/* which of the unit's hands (0, 1) and slots (2, 3) may take the weapon:
   free hands, a second hand for dual-wieldable weapons, a matching weapon
   replaced only by a fresher one, an empty weapon only when it adds
   rounds, not a fully used one for AIs; the player code and the engine
   have the last word, then the weapon learns its holder. A weapon's rounds
   are its magazines' (+0x22a, 0x10 bytes each), or its definition's
   (+0x2c4, 0x5c bytes each) for weapons weapon_has_infinite_ammunition says refill and, when
   counting a held weapon in a multiplayer engine mode 7 with option 0x20,
   for the dropped weapon of a player on a flagged team; retail expands both
   counts in place */
// @retail 0xcd7b0
bool __stdcall unit_get_weapon_pickup_options(long unit_index, long weapon_index, bool *modes)
{
	bool result = false;

	if (unit_can_ready_weapon(unit_index, NONE, weapon_index))
	{
		s_unit *unit = UNIT_GET(unit_index);
		s_unit *weapon = UNIT_GET(weapon_index);
		long definition_index = UNIT_GET(weapon_index)->definition_index;
		byte *weapon_tag_bytes = g_tag_instances[definition_index & 0xffff].bytes;
		long magazine_count = *(long *)(weapon_tag_bytes + 0x2c0);
		long first_slot = NONE;
		bool weapon_empty = false;
		bool second_hand_only;
		bool has_rounds = false;
		bool dual_wieldable;
		long total = 0;
		long hand;
		bool loaded = false;
		bool empty = false;
		long i = 0;

		while (i < magazine_count)
		{
			short rounds_total_maximum = *(short *)(*(byte **)(weapon_tag_bytes + 0x2c4) + i * 0x5c + 8);

			if (rounds_total_maximum > 0)
			{
				if (*(short *)((byte *)weapon + i * 0x10 + 0x22c) == 0 && *(short *)((byte *)weapon + i * 0x10 + 0x22a) == 0)
				{
					empty = true;
				}
				else
				{
					loaded = true;
				}
			}
			i++;
		}
		if (empty && !loaded)
		{
			weapon_empty = true;
		}
		byte *unit_flag_bytes = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
		dual_wieldable = bit_vector_test((dword const *)(unit_flag_bytes + 0x12c), 22) ||
			bit_vector_test((dword const *)(unit_flag_bytes + 0x12c), 23);
		byte *hand_definition = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
		second_hand_only = bit_vector_test((dword const *)(hand_definition + 0x12c), 23);
		for (long i = 0; i < 4; i++)
		{
			if (unit->weapon_object_indices[i] != NONE)
			{
				bool matches = weapon->definition_index == UNIT_GET(unit->weapon_object_indices[i])->definition_index ||
					*(long *)(weapon_tag_bytes + 0x304) == UNIT_GET(unit->weapon_object_indices[i])->definition_index;

				if (matches)
				{
					if (first_slot == NONE)
					{
						first_slot = i;
					}
					for (long m = 0; m < *(long *)(weapon_tag_bytes + 0x2c0); m++)
					{
						long rounds = weapon_get_reserve_rounds(m, unit->weapon_object_indices[i], true);

						if (rounds > 0)
						{
							has_rounds = true;
							total += rounds;
						}
					}
				}
			}
		}
		long held[2];
		memset(modes, 0, 4 * sizeof(bool));
		for (hand = 0; hand < 2; hand++)
		{
			modes[hand] = true;
			modes[hand + 2] = true;

			held[hand] = unit_action_pool_hand_weapon_get(g_object_headers, unit_index, hand);
			if (held[hand] != NONE)
			{
				s_unit *held_weapon = UNIT_GET(held[hand]);

				byte *held_definition = UNIT_DEFINITION_GET(UNIT_GET(held[hand]));
				bool held_flag = bit_vector_test((dword const *)(held_definition + 0x12c), 3);

				if (held_flag || *((char *)held_weapon + 0x20c) == 1 || *((char *)held_weapon + 0x20c) == 2)
				{
					modes[hand] = false;
				}
			}
			else
			{
				modes[hand + 2] = false;
			}
		}
		bool dual[2];
		memset(dual, 0, sizeof(dual));
		if (dual_wieldable)
		{
			bool first_dual_wieldable = false;

			if (held[0] != NONE)
			{
				s_unit *first_weapon = UNIT_GET(held[0]);
				byte *held_definition = UNIT_DEFINITION_GET(first_weapon);

				first_dual_wieldable = bit_vector_test((dword const *)(held_definition + 0x12c), 22) ||
					bit_vector_test((dword const *)(held_definition + 0x12c), 23);
			}
			if (!first_dual_wieldable)
			{
				modes[1] = false;
				modes[3] = false;
			}
			if (second_hand_only)
			{
				modes[0] = false;
				modes[2] = false;
			}
			bool second_held = held[1] != NONE;

			dual[0] = second_held;
			dual[1] = held[0] != NONE;
		}
		else
		{
			modes[1] = false;
			modes[3] = false;
		}
		if (first_slot != NONE)
		{
			for (hand = 0; hand < 2; hand++)
			{
				bool hand_dual = dual[hand];

				if (!hand_dual)
				{
					modes[hand] = hand_dual;
				}
				if (modes[hand + 2])
				{
					if ((weapon->definition_index == UNIT_GET(held[hand])->definition_index ||
						*(long *)(weapon_tag_bytes + 0x304) == UNIT_GET(held[hand])->definition_index) &&
						*(real *)((byte *)UNIT_GET(held[hand]) + 0x184) > *(real *)((byte *)weapon + 0x184))
					{
						continue;
					}
					if (weapon->definition_index == UNIT_GET(held[hand])->definition_index ||
						*(long *)(weapon_tag_bytes + 0x304) == UNIT_GET(held[hand])->definition_index || !hand_dual)
					{
						modes[hand + 2] = false;
						modes[hand] = false;
					}
				}
			}
		}
		if (weapon_empty)
		{
			for (hand = 0; hand < 2; hand++)
			{
				if (!has_rounds)
				{
					dual[hand] = false;
				}
				else if (dual[hand] && held[hand] != NONE)
				{
					long held_index = held[hand];
					s_unit *held_weapon = UNIT_GET(held_index);
					byte *held_definition = UNIT_DEFINITION_GET(held_weapon);

					if (held_weapon->definition_index == weapon->definition_index)
					{
						long held_total = 0;

						for (long m = 0; m < *(long *)(held_definition + 0x2c0); m++)
						{
							long rounds = weapon_get_reserve_rounds(m, held[hand], true);

							held_total += rounds;
						}
						if (held_total == total)
						{
							dual[hand] = false;
						}
					}
				}
				if (!dual[hand])
				{
					modes[hand] = false;
					modes[hand + 2] = false;
				}
			}
		}
		if (unit->actor_index != NONE &&
			((weapon_uses_heat(weapon_index) && *(real *)((byte *)weapon + 0x184) == 1.0f) || weapon_empty))
		{
			modes[0] = false;
			modes[1] = false;
			modes[2] = false;
			modes[3] = false;
		}
		if (unit->player_index != NONE)
		{
			long owner_index = unit->player_index;

			player_restrict_weapon_pickup_options(owner_index, weapon_index, modes);
		}
		for (hand = 0; hand < 2; hand++)
		{
			if (modes[hand] || modes[hand + 2])
			{
				result = true;
				long player_index = unit->player_index;

				if (player_index != NONE)
				{
					bool can_pick_up = true;

					if (game_engine_is_active())
					{
						can_pick_up = ((c_unit_engine_view *)game_engine_get())->may_pick_up_weapon(player_index, weapon_index);
					}
					result = can_pick_up;
				}
				if (result)
				{
					weapon_request_animations(weapon_index, unit_index);
				}
				break;
			}
		}
	}
	return result;
}

/* the unit's control update: counts down its ragdoll (+0x1f5) and two
   short timers, crouches or stands by the control bits, keeps its weapon
   and grenade choices, zoom (with the weapon's or the globals' zoom
   sounds), and passes each hand's trigger state to its weapon; whether
   anything changed */
// @retail 0xc58f0
bool __stdcall unit_update_weapon_control(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	bool changed = false;

	if (!(TEST_FIELD_BIT((definition->unit.flags >> 11) & 1)))
	{
		if ((char)unit->weapon_drop_ticks > 0)
		{
			if (--unit->weapon_drop_ticks == 0)
			{
				unit_request_by_type(unit_index, 0x13);
				unit_request_by_type(unit_index, 9);
			}
			changed = true;
		}
		if (unit->primary_fire_blend_ticks > 0)
		{
			unit->primary_fire_blend_ticks--;
			changed = true;
		}
		if (unit->secondary_fire_blend_ticks > 0)
		{
			unit->secondary_fire_blend_ticks--;
			changed = true;
		}
		if (TEST_FIELD_BIT((unit->state_flags >> 1) & 1))
		{
			dword control = unit->input_buttons;

			if (!(control & 0x8000000) && !((1 << unit->type) & 1 && control & 0x4000))
			{
				if (!(byte)unit_animation_is_weapon_raised(unit_index))
				{
					unit_animation_raise_weapon(unit_index, 0.5f);
					changed = true;
				}
			}
			else if (!(byte)unit_animation_is_weapon_lowered(unit_index))
			{
				unit_animation_lower_weapon(unit_index, 0.5f);
				changed = true;
			}
		}
	}
	if (!(TEST_FIELD_BIT((definition->unit.flags >> 10) & 1)) && !(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted)))
	{
		if (*((byte *)unit + 0x19) & 8)
		{
			unit_request_by_type(unit_index, 0x13);
			unit_request_by_type(unit_index, 9);
		}
		else
		{
			for (long hand = 0; hand < 2; hand++)
			{
				long current = (&unit->current_weapon_index)[hand];
				long wanted = (&unit->desired_primary_slot)[hand];

				if (current != NONE)
				{
					unit->last_weapon_ready_time[current] = g_game_time_globals->game_time;
				}
				if (wanted != current)
				{
					if (hand == 0)
					{
						unit_request_by_type(unit_index, 8);
					}
					else if (hand == 1)
					{
						unit_request_by_type(unit_index, 0x12);
					}
				}
			}
		}
		if (unit->input_buttons & 0x10000000)
		{
			unit_request_by_type(unit_index, 0);
			unit_request_by_type(unit_index, 0xa);
		}
		if (unit->next_grenade_index != unit->current_grenade_index && !unit_animation_blocks_new_action(unit_index))
		{
			short grenade_type = unit_find_next_grenade_type(unit_index, unit->next_grenade_index, 0);

			if (grenade_type != NONE)
			{
				unit->current_grenade_index = (char)grenade_type;
			}
		}
		short zoom = unit_can_zoom(unit_index) ? unit->desired_zoom_level : NONE;
		if (unit->current_magnification_step != zoom)
		{
			unit->current_magnification_step = zoom;
			if (unit->current_magnification_step == NONE)
			{
				unit->zoom_transition = 0.0f;
			}
			s_unit *holder = UNIT_GET(unit_index);
			s_record_pool *pool = g_object_headers;
			short index = holder->current_weapon_index;
			long weapon_index = NONE;

			if (index != NONE)
			{
				weapon_index = holder->weapon_object_indices[index];
			}
			real scale = 1.0f;
			long sound;

			if (weapon_index != NONE && *(short *)(UNIT_DEFINITION_GET(((s_unit_header *)pool->data)[(weapon_index) & 0xffff].unit) + 0x1fe) > 0)
			{
				byte *weapon_tag_bytes = UNIT_DEFINITION_GET(((s_unit_header *)pool->data)[(weapon_index) & 0xffff].unit);

				if (unit->current_magnification_step == NONE)
				{
					sound = *(long *)(weapon_tag_bytes + 0x278);
				}
				else
				{
					sound = *(long *)(weapon_tag_bytes + 0x270);
					short levels = *(short *)(weapon_tag_bytes + 0x1fe);

					if (levels > 1)
					{
						scale = (real)unit->current_magnification_step / (real)(levels - 1);
					}
				}
			}
			else
			{
				byte *globals = *(byte **)((byte *)g_globals_tag + 0x134);

				if (unit->current_magnification_step == NONE)
				{
					sound = *(long *)(globals + 0xd0);
				}
				else
				{
					sound = *(long *)(globals + 0xc8);
					long levels = *(long *)(globals + 0xb8);

					if (levels > 1)
					{
						scale = (real)unit->current_magnification_step / (real)(levels - 1);
					}
				}
			}
			if (sound != NONE)
			{
				s_sound_label_play play;

				play.label = NONE;
				play.tag_index = sound;
				play.scale = scale;
				play.variant = 0;
				sound_play_at_marker_position(unit_index, &play, 0x4000095);
			}
		}
	}
	if (!(TEST_FIELD_BIT((definition->unit.flags >> 11) & 1)))
	{
		for (long hand = 0; hand < 2; hand++)
		{
			bool first = hand == 0;

			if ((&unit->current_weapon_index)[hand] == NONE)
			{
				continue;
			}
			long weapon_index = unit_inventory_weapon_index(unit_index, (&UNIT_GET(unit_index)->current_weapon_index)[hand]);
			bool held = unit_animation_blocks_new_action(unit_index);

			if (unit->forced_button_ticks > 0)
			{
				held = false;
			}
			if (unit_action_active(unit_index, 0x16) || unit_action_active(unit_index, 0x1a) ||
				unit_action_active(unit_index, 0x1b) || unit_action_active(unit_index, first ? 8 : 0x12))
			{
				held = true;
			}
			dword control = unit->input_buttons;
			s_weapon_control_flags flags;

			if (first)
			{
				flags.bits = 0;
				flags.bits = TEST_FIELD_BIT((control >> 16) & 1) ? flags.bits | 2 : (word)(flags.bits & (word)~2);
				flags.bits = TEST_FIELD_BIT((control >> 17) & 1) ? flags.bits | 4 : (word)(flags.bits & (word)~4);
				flags.bits = TEST_FIELD_BIT((control >> 18) & 1) ? flags.bits | 8 : (word)(flags.bits & (word)~8);
				flags.bits = TEST_FIELD_BIT((control >> 19) & 1) ? flags.bits | 0x10 : (word)(flags.bits & (word)~0x10);
				flags.bits = TEST_FIELD_BIT((control >> 20) & 1) ? flags.bits | 1 : (word)(flags.bits & (word)~1);
				flags.bits = TEST_FIELD_BIT((control >> 30) & 1) ? flags.bits | 0x80 : (word)(flags.bits & (word)~0x80);
			}
			else
			{
				flags.bits = 0;
				flags.bits = TEST_FIELD_BIT((control >> 21) & 1) ? flags.bits | 2 : (word)(flags.bits & (word)~2);
				flags.bits = TEST_FIELD_BIT((control >> 22) & 1) ? flags.bits | 4 : (word)(flags.bits & (word)~4);
				flags.bits = TEST_FIELD_BIT((control >> 23) & 1) ? flags.bits | 8 : (word)(flags.bits & (word)~8);
				flags.bits = TEST_FIELD_BIT((control >> 24) & 1) ? flags.bits | 0x10 : (word)(flags.bits & (word)~0x10);
				flags.bits = TEST_FIELD_BIT((control >> 25) & 1) ? flags.bits | 1 : (word)(flags.bits & (word)~1);
				flags.bits = TEST_FIELD_BIT((control >> 31) & 1) ? flags.bits | 0x80 : (word)(flags.bits & (word)~0x80);
			}
			flags.bits = TEST_FIELD_BIT((control >> 29) & 1) ? flags.bits | 0x100 : (word)(flags.bits & (word)~0x100);
			flags.bits = held ? flags.bits | 0x20 : (word)(flags.bits & (word)~0x20);
			flags.bits = unit->current_magnification_step != NONE ? flags.bits | 0x40 : (word)(flags.bits & (word)~0x40);
			real rate = first ? *(real *)&unit->primary_trigger_pull : *(real *)&unit->secondary_trigger_pull;
			weapon_set_control_input(weapon_index, flags, rate);
		}
		unit_drop_unpaired_second_weapon(unit_index);
	}
	return changed;
}

/* the first byte of the unit's state record as bits: whether the aim and the look turn within limits */
struct s_unit_turn_state_view
{
	word unknown0 : 5;
	word aim_limits_on : 1;
	word look_limits_on : 1;
	word unknown7 : 1;
};

/* turns the unit's aim (+0x168) toward its desired aim (+0x15c) and its
   look (+0x18c) toward +0x180 at the definition's rates (scaled while it
   is in state 1 at +0x1bc), within its aim and look limits when they are
   on (unit_turn_direction_within_limits); records the aim's turn speeds (+0x243, +0x1f8); whether
   either moved */
// Each share is the turned angle over the rate product, clamped in place in its own slot; the
// state pointer is taken before the two aim rates, and the look frame's position is set after its axes.
// @retail 0xc60c0
bool __stdcall unit_update_aim_and_look(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	bool moved = false;

	if (!(TEST_FIELD_BIT((definition->unit.flags >> 10) & 1)) && !(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted)))
	{
		vector3f old_aim = unit->aim_direction;
		vector3f old_look = *(vector3f *)&unit->look_direction;
		real scale = unit->aiming_mode == 1 ? definition->unit.casual_aiming_modifier : 1.0f;
		byte *state = (byte *)unit + unit->animation_control_offset;
		real arg_3097c5_2 = definition->unit.aiming_velocity_maximum * scale;
		real pitch_rate = definition->unit.aiming_acceleration_maximum * scale;

		if (arg_3097c5_2 == 0.0f && pitch_rate == 0.0f)
		{
			unit->aim_direction = unit->aim_goal;
			if (unit_aim_limits_apply(unit_index))
			{
				unit_clamp_aim_direction(unit_index, &unit->aim_direction, false);
			}
			unit->aim_angular_velocity = *g_real_math_zero_vector3d;
		}
		else if (TEST_FIELD_BIT(((s_unit_turn_state_view *)state)->aim_limits_on))
		{
			transform4x3f frame;

			frame.scale = 1.0f;
			object_get_facing_in_world(unit_index, &frame.forward, &frame.up);
			frame.position = *g_real_math_origin3d;
			cross3f_staged(&frame.up, &frame.forward, &frame.left);
			unit_turn_direction_within_limits(&frame, &unit->aim_direction, &unit->aim_goal, g_game_time_globals->rate, &unit->aim_angular_velocity,
				(real const *)(state + 4), arg_3097c5_2, pitch_rate);
		}
		else
		{
			vector3f_turn_with_acceleration(&unit->aim_direction, &unit->aim_goal, g_game_time_globals->rate, &unit->aim_angular_velocity, arg_3097c5_2, pitch_rate);
		}
		real yaw_share;
		real pitch_share;
		if (0.0f == definition->unit.aiming_velocity_maximum)
		{
			yaw_share = 0.0f;
			pitch_share = 0.0f;
		}
		else
		{
			vector3f new_flat;
			vector3f old_flat;

			yaw_share = vector3f_angle_between(&unit->aim_direction, &old_aim) / (g_game_time_globals->rate * definition->unit.aiming_velocity_maximum);
			if (0.0f > yaw_share)
			{
				yaw_share = 0.0f;
			}
			else if (yaw_share > 1.0f)
			{
				yaw_share = 1.0f;
			}
			old_flat = old_aim;
			new_flat = unit->aim_direction;
			old_flat.k = 0.0f;
			new_flat.k = 0.0f;
			vector3f_normalize_or_default(&old_flat, g_real_math_up3d);
			vector3f_normalize_or_default(&new_flat, g_real_math_up3d);
			pitch_share = vector3f_angle_between(&old_flat, &new_flat) / (g_game_time_globals->rate * definition->unit.aiming_velocity_maximum);
			if (0.0f > pitch_share)
			{
				pitch_share = 0.0f;
			}
			else if (pitch_share > 1.0f)
			{
				pitch_share = 1.0f;
			}
		}
		unit->aim_speed_fraction = (byte)(long)(yaw_share * 255.0f);
		unit->horizontal_aim_speed_fraction = (byte)(long)(pitch_share * 255.0f);
		real look_yaw_rate = definition->unit.looking_velocity_maximum * scale;
		real look_pitch_rate = definition->unit.looking_acceleration_maximum * scale;
		if (look_yaw_rate == 0.0f && look_pitch_rate == 0.0f)
		{
			*(vector3f *)&unit->look_direction = unit->look_goal;
			unit_clamp_aim_direction(unit_index, (vector3f *)&unit->look_direction, true);
			unit->look_angular_velocity = *g_real_math_zero_vector3d;
		}
		else if (TEST_FIELD_BIT(((s_unit_turn_state_view *)state)->look_limits_on))
		{
			transform4x3f frame;

			frame.scale = 1.0f;
			object_get_facing_in_world(unit_index, &frame.forward, &frame.up);
			frame.forward = unit->aim_direction;
			cross3f_staged(&frame.up, &frame.forward, &frame.left);
			cross3f_staged(&frame.forward, &frame.left, &frame.up);
			frame.position = *g_real_math_origin3d;
			unit_turn_direction_within_limits(&frame, (vector3f *)&unit->look_direction, &unit->look_goal, g_game_time_globals->rate, &unit->look_angular_velocity,
				(real const *)(state + 0x14), look_yaw_rate, look_pitch_rate);
		}
		else
		{
			vector3f_turn_with_acceleration((vector3f *)&unit->look_direction, &unit->look_goal, g_game_time_globals->rate, &unit->look_angular_velocity, look_yaw_rate, look_pitch_rate);
		}
		if (!(0.0001f > (real)fabs(old_aim.i - unit->aim_direction.i) && 0.0001f > (real)fabs(old_aim.j - unit->aim_direction.j) &&
			0.0001f > (real)fabs(old_aim.k - unit->aim_direction.k) &&
			0.0001f > (real)fabs(old_look.i - ((vector3f *)&unit->look_direction)->i) &&
			0.0001f > (real)fabs(old_look.j - ((vector3f *)&unit->look_direction)->j) &&
			0.0001f > (real)fabs(old_look.k - ((vector3f *)&unit->look_direction)->k)))
		{
			moved = true;
			object_request_late_update(unit_index);
		}
	}
	return moved;
}

/* a direction from a yaw and a pitch */
#if GAME_BUILD
/* retail expands this on the float unit: neither the angles nor a factor is rounded there */
static void unit_direction_from_angles(vector3f *direction, double yaw, double pitch)
{
	double cosine = cos(pitch);

	direction->i = (real)(cos(yaw) * cosine);
	direction->j = (real)(sin(yaw) * cosine);
	direction->k = (real)sin(pitch);
}
#else
static void unit_direction_from_angles(vector3f *direction, real yaw, real pitch)
{
	real cosine = (real)cos(pitch);

	direction->i = (real)cos(yaw) * cosine;
	direction->j = (real)sin(yaw) * cosine;
	direction->k = (real)sin(pitch);
}
#endif

/* a world vector in a frame's axes, and back */
static void unit_vector_to_frame(vector3f *out, transform4x3f const *frame, vector3f const *v)
{
	vector3f c;

	c.i = v->i;
	c.j = v->j;
	c.k = v->k;
	real x = frame->forward.i * c.i + frame->forward.k * c.k + frame->forward.j * c.j;
	real y = frame->left.j * c.j + frame->left.i * c.i + frame->left.k * c.k;
	real z = frame->up.i * c.i + frame->up.k * c.k + frame->up.j * c.j;
	out->i = x;
	out->j = y;
	out->k = z;
}

static void unit_vector_from_frame(vector3f *out, transform4x3f const *frame, vector3f const *v)
{
	out->i = frame->up.i * v->k + frame->left.i * v->j + frame->forward.i * v->i;
	out->j = frame->up.j * v->k + frame->left.j * v->j + frame->forward.j * v->i;
	out->k = frame->up.k * v->k + frame->left.k * v->j + frame->forward.k * v->i;
}

real arccosine_clamped(real cosine);

/* turns a direction toward a desired one within yaw and pitch limits (in
   a frame, when given), keeping an angular velocity: plans both angles'
   motions under a speed limit and an acceleration (unit_turn_motion_plan), evens them
   (unit_turn_motion_synchronize), steps them (unit_turn_motion_step), snapping when both are done */
// @retail 0xc7840
void unit_turn_direction_within_limits(transform4x3f const *frame, vector3f *current, vector3f const *desired, real rate, vector3f *velocity,
	real const *limits, real max_speed, real acceleration)
{
	vector2f speed;
	vector3f local_current_direction;
	vector3f local_desired_direction;

	if (frame)
	{
		unit_vector_to_frame(&local_current_direction, frame, current);
		unit_vector_to_frame(&local_desired_direction, frame, desired);
#if GAME_BUILD
		/* the order in which retail adds here: the last bit of the sum depends on it */
		local_desired_direction.j = frame->left.i * desired->i + frame->left.k * desired->k + frame->left.j * desired->j;
#endif
	}
	else
	{
		local_current_direction = *current;
		local_desired_direction = *desired;
	}
	bool wraps = limits[1] - limits[0] - 6.2831855f > -0.0001f;
	vector2f current_angles;
	vector3f_get_yaw_and_pitch(&current_angles, &local_current_direction);
	vector2f target_angles;
	vector3f_get_yaw_and_pitch(&target_angles, &local_desired_direction);
	bool unchanged = true;

	if (wraps)
	{
		if (limits[0] > target_angles.i)
		{
			target_angles.i += 6.2831855f;
		}
		else if (target_angles.i > limits[1])
		{
			target_angles.i -= 6.2831855f;
		}
	}
	else if (limits[0] > target_angles.i)
	{
		target_angles.i = limits[0];
		unchanged = false;
	}
	else if (target_angles.i > limits[1])
	{
		target_angles.i = limits[1];
		unchanged = false;
	}
	if (limits[2] > target_angles.j)
	{
		target_angles.j = limits[2];
		unchanged = false;
	}
	else if (target_angles.j > limits[3])
	{
		target_angles.j = limits[3];
		unchanged = false;
	}
	vector3f target;
	if (unchanged)
	{
		target = *desired;
	}
	else
	{
		unit_direction_from_angles(&target, target_angles.i, target_angles.j);
		if (frame)
		{
			matrix_transform_vector(frame, &target, &target);
			vector3f_normalize_get_length(&target);
		}
	}
	vector3f axis = *velocity;
	real speed_magnitude = vector_normalize_in_place(&axis);
	if (speed_magnitude != 0.0f)
	{
		vector3f predicted;
#if GAME_BUILD
		double angle = (double)speed_magnitude * rate; /* unrounded in retail, as are the next two angles below */
#else
		real angle = speed_magnitude * rate;
#endif

		predicted = local_current_direction;
		vector3f_rotate_about_axis(&predicted, &axis, (real)sin(angle), (real)cos(angle));
		vector2f predicted_angles;
		vector3f_get_yaw_and_pitch(&predicted_angles, &predicted);
#if GAME_BUILD
		real inverse_rate = 1.0f / rate; /* retail divides once and multiplies both */
		speed.i = (predicted_angles.i - current_angles.i) * inverse_rate;
		speed.j = (predicted_angles.j - current_angles.j) * inverse_rate;
#else
		speed.i = (predicted_angles.i - current_angles.i) / rate;
		speed.j = (predicted_angles.j - current_angles.j) / rate;
#endif
	}
	else
	{
		speed.i = 0.0f;
		speed.j = 0.0f;
	}
	vector2f offset;

	offset.i = current_angles.i - target_angles.i;
	offset.j = current_angles.j - target_angles.j;
	if (wraps)
	{
		if (offset.i > 3.1415927f)
		{
			offset.i -= 6.2831855f;
		}
		else if (-3.1415927f > offset.i)
		{
			offset.i += 6.2831855f;
		}
	}
	s_unit_motion yaw_motion;
	s_unit_motion pitch_motion;
	unit_turn_motion_plan(offset.i, speed.i, max_speed, acceleration, &yaw_motion);
	unit_turn_motion_plan(offset.j, speed.j, max_speed, acceleration, &pitch_motion);
	unit_turn_motion_synchronize(&yaw_motion, &pitch_motion, acceleration);
	vector2f new_speed;
	bool yaw_done = unit_turn_motion_step(&yaw_motion, rate, offset.i, speed.i, &new_speed.i, &offset.i);
	bool pitch_done = unit_turn_motion_step(&pitch_motion, rate, offset.j, speed.j, &new_speed.j, &offset.j);
	if (yaw_done && pitch_done)
	{
		*current = target;
		*velocity = *g_real_math_zero_vector3d;
		return;
	}
	vector2f angles;

	angles.i = offset.i + target_angles.i;
	angles.j = offset.j + target_angles.j;
	if (wraps)
	{
		if (limits[0] > angles.i)
		{
			angles.i += 6.2831855f;
		}
		else if (angles.i > limits[1])
		{
			angles.i -= 6.2831855f;
		}
	}
	else if (limits[0] > angles.i)
	{
		angles.i = limits[0];
	}
	else if (angles.i > limits[1])
	{
		angles.i = limits[1];
	}
	if (limits[2] > angles.j)
	{
		angles.j = limits[2];
	}
	else if (angles.j > limits[3])
	{
		angles.j = limits[3];
	}
	vector3f direction;
	vector3f next;
	unit_direction_from_angles(&direction, angles.i, angles.j);
#if GAME_BUILD
	double next_yaw = (double)new_speed.i * rate + angles.i;
	double next_pitch = (double)new_speed.j * rate + angles.j;
#else
	real next_yaw = new_speed.i * rate + angles.i;
	real next_pitch = new_speed.j * rate + angles.j;
#endif
	unit_direction_from_angles(&next, next_yaw, next_pitch);
#if GAME_BUILD
	real dot = next.k * direction.k + next.j * direction.j + next.i * direction.i; /* retail's order: near 1 the last bit shows */
#else
	real dot = dot3f(&next, &direction);
#endif
	if (-1.0f > dot)
	{
		dot = -1.0f;
	}
	else if (dot > 1.0f)
	{
		dot = 1.0f;
	}
	cross3f(&direction, &next, velocity);
	vector3f_normalize_get_length(velocity);
#if GAME_BUILD
	real turn = (real)(acos(dot) / rate); /* arccosine_clamped's result, which retail divides unrounded; dot is held to its range above */
#else
	real turn = arccosine_clamped(dot) / rate;
#endif
	if (turn > max_speed)
	{
		turn = max_speed;
	}
	velocity->i *= turn;
	velocity->j *= turn;
	velocity->k *= turn;
	if (frame)
	{
		unit_vector_from_frame(current, frame, &direction);
		vector3f_normalize_get_length(current);
	}
	else
	{
		*current = direction;
	}
}

/* the unit's reaction to a damage report: the campaign's explosive
   grenade chain, the player controller's report, its shield recharge
   delay and stun, the timer +0x2bc, its death direction, the player and
   betrayal bookkeeping, the hit animation, the actor's perception of the
   attacker, its camera shake and, when it was a killing blow, its death */
// The owner is filled in object, player, team order and the event byte is stored before the owner copy (both part of
// the match); unit_play_damage_reaction takes (unit_index, type, value, direction), as its callers pass them; the victim's player index
// is named for the game_engine_player_take_hit test and call. The shake reads the definition's fields at each use, and ai_on_unit_damage_impulse takes
// (unit_index, shake, direction): the direction argument is set up before the shake math, so that block starts with
// its own register for the definition (retail's `mov eax, edx`) instead of keeping it in EBX.
// @retail 0xca0b0
void __stdcall unit_on_damaged(long unit_index, s_damage_report const *report)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *definition = g_tag_instances[report->definition_index & 0xffff].bytes;
	bool hard = report->flags & 1;
	real total = report->shield_damage;

	/* retail loads +0x48 first; a single sum expression is emitted with +0x44 first */
	total += report->body_damage;

	if (report->flags & 0x80)
	{
		unit->state_flags |= 0x8000000;
		if (g_current_game_options->state == 1 && g_campaign_modifiers_active[1])
		{
			byte *globals = (byte *)g_globals_tag;
			byte *grenade = *(void **)(globals + 0x100) ? *(byte **)(globals + 0x104) + 0x2c : 0;
			byte *grenade_definition = g_tag_instances[*(long *)(grenade + 0x20) & 0xffff].bytes;
			long damage_definition_index = *(long *)(grenade_definition + 0x110);
			s_damage_owner owner;

			/* retail re-reads the unit from the object table here instead of using its register */
			owner.object_index = UNIT_GET(unit_index)->owner_object_index;
			owner.player_index = UNIT_GET(unit_index)->credited_player_index;
			owner.team = UNIT_GET(unit_index)->owner_team;
			if (damage_definition_index != NONE)
			{
				point3f center;
				s_damage_event damage;

				/* retail sets the material before the record is initialized, which then replaces it with its default */
				damage.material_index = NONE;
				object_get_world_position(unit_index, &center);
				damage_event_initialize(&damage, damage_definition_index);
				*(byte *)&damage.attack_category = 4;
				damage.owner = owner;
				damage.scale = 1.0f;
				object_get_root_location(unit_index, (s_location *)&damage.leaf_index);
				damage.origin = center;
				damage.position = center;
				damage_apply_in_radius(&damage, NONE);
			}
			effect_start_at_object_position(unit_index, (s_effect_owner const *)&owner, 0.0f, *(long *)(grenade_definition + 0x128), 0.0f, 0,
				0);
		}
	}
	if (unit_get_player_index(unit_index) != NONE)
	{
		long player_index = unit_get_player_index(unit_index);
		long controller = *(short *)((byte *)g_player_records->data + (player_index & 0xffff) * 0x21c + 0x28);

		if (controller != NONE)
		{
			camera_effects_on_damage(controller, report->definition_index, (void *)&report->owner, (void *)&report->direction, 0,
				report->scale, report->feedback_scale, (report->flags >> 3) & 1);
		}
	}
	real shield = unit->lingering_body_damage + unit->lingering_shield_damage;
	if (shield > 0.0f)
	{
		unit->pending_damage_category = *(word *)(definition + 0x12);
		unit->damage_report_delay_ticks = (short)unit_round(g_game_time_globals->ticks_per_second * 1.5f);
		if (shield < unit->peak_recent_damage)
		{
			shield = unit->peak_recent_damage;
		}
		unit->peak_recent_damage = shield;
		if (report->owner.object_index != NONE)
		{
			unit->pending_attacker_index = report->owner.object_index;
		}
	}
	if (report->body_damage > 0.0f || report->shield_damage > 0.0f)
	{
		unit_camouflage_weaken(unit_index, *(real *)(definition + 0x30), 0.0f);
	}
	if (report->reaction_type > 0)
	{
		unit_play_damage_reaction(unit_index, report->reaction_type, (word)report->reaction_animation_index, (point2f const *)&report->direction);
	}
	long victim_player_index = unit->player_index;
	if (report->owner.player_index != NONE && victim_player_index != NONE &&
		report->shield_damage + report->body_damage > 0.0001f)
	{
		game_engine_player_take_hit(report->owner.player_index, victim_player_index, (report->flags >> 4) & 1);
	}
	if (report->owner.player_index != NONE || report->owner.object_index != NONE)
	{
		unit_remember_attacker(unit_index, total, *(short *)(definition + 0x12), hard, report->owner.player_index,
			report->owner.team, report->owner.object_index, report->damage_kind);
	}
	dword flags = report->flags;
	if (!(flags & 0x20) && (flags & 1 || report->body_damage > 0.0f || report->shield_damage > 0.0f))
	{
		unit_dialogue_react_to_damage(unit_index, (flags >> 6) & 1, unit->recent_body_damage, unit->recent_shield_damage, report->definition_index, hard);
	}
	if (report->body_damage > 0.0f || report->shield_damage > 0.0f)
	{
		unit_zoom_cancel(unit_index, false);
	}
	long attacker_index = report->owner.object_index;
	s_unit *attacker = (s_unit *)object_try_get(attacker_index, 3);
	if (unit->actor_index != NONE || (attacker && attacker->actor_index != NONE))
	{
		short type = *(short *)(definition + 0x12);

		switch ((report->damage_kind & 0x3f) - 0x1d)
		{
		case 0:
		case 1:
		case 2:
		case 3:
		case 4:
		case 6:
		case 8:
		case 9:
			if ((report->damage_kind & 0xc0) == 0xc0)
			{
				type = 9;
			}
			break;
		}
		if (hard)
		{
			ai_on_unit_killed(unit_index, attacker_index, type, total);
		}
		else if (!TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted))
		{
			ai_on_unit_damaged(unit_index, attacker_index, type, total, (long)&report->direction, false);
		}
	}
	if (g_current_game_options->mode != 4 && unit->actor_index != NONE && report->flags & 4)
	{
		if (*(real *)(definition + 0x58) > report->distance)
		{
			real shake = (*(real *)(definition + 0x58) - report->distance) / *(real *)(definition + 0x58) *
				(*(real *)(definition + 0x60) - *(real *)(definition + 0x5c)) + *(real *)(definition + 0x5c);

			ai_on_unit_damage_impulse(unit_index, shake, &report->direction);
		}
	}
	if (unit->player_index != NONE && *(real *)(definition + 0x34) > 0.0f && g_current_game_options->state == 2)
	{
		byte *globals = *(byte **)((byte *)g_globals_tag + 0x134);
		real add = *(real *)(definition + 0x34) * report->scale;
		real cap = *(real *)(definition + 0x38) * report->scale;

		if (0.0f > add)
		{
			add = 0.0f;
		}
		if (0.0f > cap)
		{
			cap = 0.0f;
		}
		else if (cap >= 1.0f)
		{
			cap = 1.0f;
		}
		if (cap > unit->stun_strength)
		{
			unit->stun_strength += add;
			if (unit->stun_strength > cap)
			{
				unit->stun_strength = cap;
			}
		}
		short ticks = (short)unit_round(g_game_time_globals->ticks_per_second * *(real *)(definition + 0x3c));
		short minimum = (short)unit_round(g_game_time_globals->ticks_per_second * *(real *)(globals + 0x84));
		short maximum = (short)unit_round(g_game_time_globals->ticks_per_second * *(real *)(globals + 0x88));
		if (unit->stun_ticks < minimum)
		{
			unit->stun_ticks = minimum;
		}
		unit->stun_ticks += ticks;
		if (unit->stun_ticks > maximum)
		{
			unit->stun_ticks = maximum;
		}
	}
	if (hard)
	{
		unit_on_death(unit_index, report->hit_node_index, (point3f const *)&report->direction, false,
			(report->flags >> 10) & 1);
	}
}

typedef char unit_state_size_check[sizeof(s_unit_control_input) == 0x7c ? 1 : -1];
typedef char unit_motion_offset_check[offsetof(s_unit_motion, braking_duration) == 0x1c ? 1 : -1];
typedef char unit_motion_position_check[offsetof(s_unit_motion, position) == 0x4 ? 1 : -1];
typedef char unit_damage_size_check[sizeof(s_damage_event) == 0x88 ? 1 : -1];
typedef char unit_damage_report_check[offsetof(s_damage_report, reaction_type) == 0x50 ? 1 : -1];

long unit_animation_get_name(long object_index);
long unit_animation_get_event_phase(long object_index, bool first);
bool vehicle_is_performing_trick(long vehicle_index);
bool unit_animation_allows_gunner(long unit_index);
bool simulation_unit_is_local_on_client(long unit_index, long flag);
void __stdcall simulation_event_request_melee_damage(long unit_index, struct s_unit_melee_hit const *hit, long damage_index);
extern short g_surface_material_none;

/* the unit's control input for a tick: its wandering direction (flag 21)
   or its facing (through its parent's node) as its desired aim and look;
   scripted controls (+0x1ec, +0x1f0); for a vehicle, its driver's
   controls and its gunner's aim and triggers when their animations allow;
   then its boost charge (+0x334, +0x338); whether anything changed */
// @retail 0xc49b0
bool __stdcall unit_update_control_input(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *definition = UNIT_DEFINITION_GET(unit);
	bool changed = false;

	unit_follow_network_controller(unit_index);
	if (TEST_FIELD_BIT((unit->state_flags >> 21) & 1))
	{
		unit_get_wander_direction(unit_index, &unit->facing_goal);
		unit->aim_goal = unit->facing_goal;
		unit->look_goal = unit->facing_goal;
		unit->throttle = *g_real_math_forward3d;
		changed = true;
		unit->input_buttons = 0;
	}
	else if (TEST_FIELD_BIT((unit->state_flags >> 1) & 1))
	{
		changed = true;
	}
	else
	{
		s_unit *object = UNIT_GET(unit_index);
		vector3f direction;

		if (object->parent_index == NONE)
		{
			direction = object->forward;
		}
		else
		{
			s_unit *parent = UNIT_GET(object->parent_index);
			transform4x3f const *node = (transform4x3f const *)((byte *)parent + *(short *)((byte *)parent + 0x116) +
				*((char *)object + 0x18) * 0x34);

			real i = object->forward.i;
			real j = object->forward.j;
			real k = object->forward.k;

			direction.i = node->up.i * k + node->left.i * j + node->forward.i * i;
			direction.j = node->up.j * k + node->left.j * j + node->forward.j * i;
			direction.k = node->up.k * k + node->left.k * j + node->forward.k * i;
		}
		unit->look_goal = direction;
		unit->aim_goal = direction;
		unit->facing_goal = direction;
		unit->throttle = *g_real_math_zero_vector3d;
		unit->input_buttons = 0;
	}
	if (!(TEST_FIELD_BIT((*(dword *)(definition + 0xbc) >> 11) & 1)))
	{
		bool frozen = TEST_FIELD_BIT((unit->state_flags >> 22) & 1);

		if (unit->forced_button_ticks > 0)
		{
			real fire;

			unit->input_buttons |= unit->forced_buttons;
			if (unit->forced_buttons & 0x10000)
			{
				long period = unit_round(g_game_time_globals->ticks_per_second * 0.25f);

				if (unit->forced_button_ticks % period == 0)
				{
					unit->input_buttons |= 0x10000;
				}
				else
				{
					unit->input_buttons &= ~0x10000;
				}
				fire = 1.0f;
			}
			else
			{
				fire = 0.0f;
			}
			*(real *)&unit->primary_trigger_pull = fire;
			if (--unit->forced_button_ticks == 0)
			{
				unit->forced_buttons = 0;
			}
			changed = true;
		}
		if (!frozen)
		{
			long driver_index = unit->driver_index;

			if (driver_index != NONE && !(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted)))
			{
				s_unit *driver = UNIT_GET(driver_index);
				long state = unit_animation_get_name(driver_index);
				bool copy;

				if (unit_animation_is_seat_entry(driver_index))
				{
					long phase = unit_animation_get_event_phase(driver_index, true);

					if (driver->player_index != NONE && !*((byte *)g_local_player_assignments + 6))
					{
						copy = phase != 2;
					}
					else
					{
						copy = phase == 1;
					}
				}
				else if (state == 0x400004a || state == 0x80000c4)
				{
					copy = unit_animation_get_event_phase(driver_index, true) == 2;
				}
				else
				{
					copy = true;
				}
				if (copy)
				{
					unit->input_buttons |= driver->input_buttons & 0xffff;
					unit->facing_goal = driver->facing_goal;
					unit->throttle = driver->throttle;
				}
				changed = true;
			}
			if (unit->gunner_index != NONE && !(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->vitality_flags)->body_depleted)) && unit_animation_allows_gunner(unit_index))
			{
				long gunner_index = unit->gunner_index;
				s_unit *gunner = UNIT_GET(gunner_index);
				long state = unit_animation_get_name(gunner_index);
				bool copy_aim;
				bool copy_controls;
				bool entering = false;
				bool leaving = false;

				if (unit_animation_is_seat_entry(gunner_index))
				{
					long phase = unit_animation_get_event_phase(gunner_index, true);

					entering = phase == 2 || phase == 0;
				}
				else if (state == 0x400004a || state == 0x80000c4)
				{
					long phase = unit_animation_get_event_phase(gunner_index, true);

					leaving = phase == 1 || phase == 0;
				}
				if (gunner->player_index != NONE && !*((byte *)g_local_player_assignments + 6))
				{
					copy_aim = !leaving;
					copy_controls = !leaving && !entering;
				}
				else
				{
					copy_aim = !leaving && !entering;
					copy_controls = !leaving && !entering;
				}
				if (copy_aim)
				{
					unit->aim_goal = gunner->aim_goal;
					unit->look_goal = gunner->aim_goal;
				}
				if (copy_controls)
				{
					unit->input_buttons |= gunner->input_buttons & 0xffff0000;
					unit->input_buttons |= gunner->input_buttons & 0x20;
					unit->primary_trigger_pull = gunner->primary_trigger_pull;
				}
				changed = true;
			}
			if (unit->input_buttons & 0xffff0000)
			{
				unit->last_weapon_input_time = g_game_time_globals->game_time;
				changed = true;
			}
		}
	}
	bool boosting = (unit->type == 1 && vehicle_is_performing_trick(unit_index)) || unit->input_buttons & 0x800;
	if (TEST_FIELD_BIT((*(dword *)(definition + 0xbc) >> 28) & 1) && (boosting || unit->boost_cycle_time > 0.0f))
	{
		if (unit->boost_cooldown_time == 0.0f)
		{
			real full = *(real *)(definition + 0x1d8) + *(real *)(definition + 0x1d4);
			if (boosting)
			{
				unit->boost_cycle_time += g_game_time_globals->rate;
				if (full > unit->boost_cycle_time)
				{
					return true;
				}
			}
			real recover;
			real cooldown;
			if (full > unit->boost_cycle_time)
			{
				if (*(real *)(definition + 0x1d4) > unit->boost_cycle_time)
				{
					recover = unit->boost_cycle_time / *(real *)(definition + 0x1d4) * *(real *)(definition + 0x1dc);
				}
				else
				{
					recover = *(real *)(definition + 0x1dc);
				}
				cooldown = (unit->boost_cycle_time + recover) * *(real *)(definition + 0x1e0) / (*(real *)(definition + 0x1dc) + full);
			}
			else
			{
				recover = *(real *)(definition + 0x1dc);
				cooldown = *(real *)(definition + 0x1e0);
			}
			if (unit_is_controlled_by_actor(unit_index))
			{
				cooldown = 0.0001f;
			}
			unit->boost_cycle_time = cooldown + recover;
			unit->boost_cooldown_time = cooldown;
			return true;
		}
		unit->boost_cycle_time -= g_game_time_globals->rate;
		if (0.0f >= unit->boost_cycle_time)
		{
			unit->boost_cycle_time = 0.0f;
			unit->boost_cooldown_time = 0.0f;
		}
		return true;
	}
	return changed;
}

/* the collision test result collision_trace_line fills (collision_queries.cpp's layout) */
struct s_unit_melee_collision
{
	long type;
	real t;
	point3f point;
	byte start_location[8];
	byte end_location[8];
	c_surface_material_index material_type;
	byte unknown26[2];
	vector3f normal;
	real distance;
	long instance_index;
	long level_instance_slot;
	long object_index;
	byte unknown44[0x4c - 0x44];
	long bsp_surface_reference[3];
	byte bsp_surface_flags[2];
	short bsp_surface_index;
};

void direction_scale(vector3f const *vector, real scale, vector3f *out); /* forced inline in src/direction_quantization.cpp */

/* the melee box and four attack damage pairs at +0x1b0 of a weapon tag */
struct s_unit_melee_entry
{
	s_tag_reference damage;
	s_tag_reference response;
};

struct s_unit_melee_box
{
	real width;
	real height;
	real depth;
	s_unit_melee_entry entries[4];
	byte seat_group;
};
typedef char assert_unit_melee_entry_size[(sizeof(s_unit_melee_entry) == 0x10) ? 1 : -1];
typedef char assert_unit_melee_box_seat[(offsetof(s_unit_melee_box, seat_group) == 0x4c) ? 1 : -1];

/* the unit's melee strike: casts a 5 by 5 fan of rays over its weapon's
   melee box along its aim, keeping the best hit (a biped first, else the
   nearest object; the first surface otherwise), picks the melee damage by
   the attack's name (or the seat's, for a seat group), damages what it
   hit (through the player code when it asks), plays the impact and
   applies the second damage to the striker */
// @retail 0xcf3d0
void __stdcall unit_strike_melee(long unit_index, long name, byte flags, real scale)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	long weapon_index = unit_get_current_weapon(unit_index);
	c_surface_material_index material_index(g_surface_material_none);
	point3f point = unit->position;
	long hit_index = NONE;
	char hit_seat = 3;
	long self_damage_index = NONE;
	short surface_type = NONE;
	long surface_a = NONE;
	long surface_b = NONE;
	long damage_index = NONE;
	vector3f normal = *g_real_math_up3d;

	if (weapon_index != NONE)
	{
		byte *weapon_tag_bytes = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
		s_unit_melee_box const *melee_box = (s_unit_melee_box const *)(weapon_tag_bytes + 0x1b0);
		short hit_type = NONE;
		real hit_t;
		point3f center;

		hit_seat = melee_box->seat_group & 0x3f;
		unit_get_eye_position(unit_index, &center);
		{
			vector3f across;
			vector3f up;

			vector3f_normalize_get_length(vector3f_get_any_perpendicular(&unit->aim_direction, &across));
			cross3f(&unit->aim_direction, &across, &up);
			direction_scale(&across, melee_box->width * 0.5f, &across);
			direction_scale(&up, melee_box->height * 0.5f, &up);
			for (long i = -2; i <= 2; i++)
			{
				for (long j = -2; j <= 2; j++)
				{
					vector3f ray;
					s_unit_melee_collision collision;

					ray.i = unit->aim_direction.i * melee_box->depth + ((real)i * across.i + (real)j * up.i);
					ray.j = unit->aim_direction.j * melee_box->depth + ((real)i * across.j + (real)j * up.j);
					ray.k = unit->aim_direction.k * melee_box->depth + ((real)i * across.k + (real)j * up.k);
					if (!collision_trace_line(0x2480000f, &center, &ray, unit_index, NONE, (s_collision_test_result *)&collision))
					{
						continue;
					}
					point = collision.point;
					normal = collision.normal;
					switch (collision.type)
					{
					case 1:
					case 3:
						if (hit_index == NONE)
						{
							material_index = collision.material_type;
							if (collision.bsp_surface_flags[0] & 8)
							{
								surface_type = collision.bsp_surface_flags[1];
								surface_a = collision.level_instance_slot;
								surface_b = collision.bsp_surface_reference[1];
							}
						}
						break;
					case 4:
					{
						long object_index = collision.object_index;
						s_unit *object = UNIT_GET(object_index);

						if (object->type == 2 && object->parent_index != NONE)
						{
							object_index = object->parent_index;
							object = UNIT_GET(object_index);
						}
						if (hit_index == NONE || (object->type == 0 && hit_type == 0 && hit_t > collision.t) ||
							(object->type == 0 && hit_type != 0))
						{
							hit_index = object_index;
							hit_type = (char)object->type;
							material_index = collision.material_type;
							hit_t = collision.t;
						}
						break;
					}
					}
				}
			}
		}
		s_unit_melee_entry const *melee = 0;
		switch (name)
		{
		case 0x500000a:
		case 0xc000073:
		case 0xe000607:
		case 0xe000608:
		case 0xe000609:
		case 0xe00060a:
			melee = &melee_box->entries[0];
			break;
		case 0xc000075:
			melee = &melee_box->entries[1];
			break;
		case 0xc000077:
			melee = &melee_box->entries[2];
			break;
		case 0xb0005b2:
		case 0x140005b3:
			melee = &melee_box->entries[3];
			break;
		}
		if (melee)
		{
			damage_index = melee->damage.tag_index;
			self_damage_index = melee->response.tag_index;
		}
		if (damage_index == NONE)
		{
			damage_index = *(long *)(weapon_tag_bytes + 0x190);
		}
		if (self_damage_index == NONE)
		{
			self_damage_index = *(long *)(weapon_tag_bytes + 0x198);
		}
		if (damage_index == NONE)
		{
			damage_index = definition->unit.melee_damage.tag_index;
		}
	}
	else
	{
		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			s_unit_definition *parent_definition = (s_unit_definition *)UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index));
			if (TEST_FIELD_BIT(UNIT_SEATS((byte *)parent_definition)[unit->parent_seat_index].flags.is_boarding_seat))
			{
				hit_index = unit->parent_index;
				damage_index = definition->unit.boarding_melee.boarding_melee_damage.tag_index;
				self_damage_index = definition->unit.boarding_melee.boarding_melee_response.tag_index;
				long graph_index = parent_definition->object.model_tag_index;
				if (graph_index != NONE)
				{
					byte *graph = g_tag_instances[graph_index & 0xffff].bytes;

					if (*(long *)(graph + 0x60))
					{
						material_index = c_surface_material_index(*(short *)(*(byte **)(graph + 0x64) + 0xce));
					}
				}
			}
		}
	}
	if (damage_index != NONE && (hit_index != NONE || surface_type != NONE))
	{
		s_unit_melee_hit hit;

		hit.object_index = hit_index;
		hit.shatter_bit_slot = surface_type;
		hit.level_instance_slot = surface_a;
		hit.bsp_surface_index = surface_b;
		hit.material_index = material_index.m_index;
		/* the header types this byte as a bool, but retail stores the seat group byte unchanged */
		*(char *)&hit.damage_reporting_type = hit_seat;
		hit.damage_scale = 0.0f > scale ? 0.0f : (scale > 1.0f ? 1.0f : scale);
		if ((unit->parent_index == NONE || unit->parent_seat_index == NONE ||
			TEST_FIELD_BIT(UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index].flags.is_boarding_seat)) && !flags)
		{
			if (simulation_unit_is_local_on_client(unit_index, 0))
			{
				simulation_event_request_melee_damage(unit_index, &hit, damage_index);
			}
			else if (!game_is_distributed_client())
			{
				unit_apply_melee_damage(unit_index, damage_index, &hit);
			}
		}
	}
	if (global_material_get(material_index.m_index))
	{
		unit_play_melee_impact_sounds(unit_index, damage_index, material_index, &point, &normal);
		if (self_damage_index != NONE)
		{
			s_damage_event damage;

			damage.material_index = NONE;
			damage_event_initialize(&damage, self_damage_index);
			damage.flags |= 8;
			damage.origin = unit->bounds_center;
			damage.direction.i = 0.0f - unit->aim_direction.i;
			damage.direction.j = 0.0f - unit->aim_direction.j;
			damage.direction.k = 0.0f - unit->aim_direction.k;
			damage.position = unit->bounds_center;
			if (!game_is_distributed_client())
			{
				damage_apply_to_object(&damage, unit_index, NONE, NONE, NONE, 0);
			}
			else
			{
				if (unit_get_player_index(unit_index) != NONE)
				{
					long player_index = unit_get_player_index(unit_index);
					long controller = *(short *)((byte *)g_player_records->data + (player_index & 0xffff) * 0x21c + 0x28);

					if (controller != NONE)
					{
						s_damage_owner owner;

						owner.player_index = NONE;
						owner.object_index = NONE;
						owner.team = NONE;
						owner.unknown0a = 0;
						camera_effects_on_damage(controller, self_damage_index, &owner, &damage.direction, 0, 1.0f, 1.0f, 0);
					}
				}
			}
		}
	}
	if (unit->player_index != NONE)
	{
		byte *player = (byte *)g_player_records->data + (unit->player_index & 0xffff) * 0x21c;

		player[0x40] = (byte)unit_round(g_game_time_globals->ticks_per_second * 0.5f);
	}
}
/* the unit object type's definition: its datum size and the callbacks it
   dispatches to (only this file's callbacks are filled in) */
struct s_unit_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short unknown0a;
	long unknown0c;
	void *functions[29];
	void *parent;
	void *self;
	byte unknown8c[0xc8 - 0x8c];
};

void __stdcall unit_clear_replicated_assignments(long object_index);
void __stdcall unit_adjust_node_orientations(long unit_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms);
void __stdcall unit_adjust_root_matrix(long unit_index, transform4x3f *matrix);
void __stdcall unit_adjust_node_matrices(long unit_index, long node_count, transform4x3f *nodes);
void __stdcall unit_dialogue_adopt_sound(long arg_0, long arg_1, long arg_2);
void __stdcall callback_ignore_argument(dword value);
struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;

/* an empty function with three arguments; retail folds it with the library's 0x2dae30 */
void __stdcall function_2dae30(long arg_0, long arg_1, long arg_2)
{
}

extern s_unit_type_definition_view g_object_type_unit;
s_unit_type_definition_view g_object_type_unit =
{
	"unit",
	'unit',
	0x348,
	NONE,
	NONE,
	{
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, (void *)unit_on_creation,
		NULL, NULL, (void *)unit_on_creation_finished, (void *)unit_on_removal,
		(void *)unit_on_update, NULL, NULL, (void *)unit_get_function_value,
		NULL, (void *)unit_clear_replicated_assignments, (void *)unit_on_object_removed, (void *)unit_on_player_removed,
		(void *)function_2dae30, NULL, NULL, (void *)unit_adjust_node_orientations,
		(void *)unit_adjust_root_matrix, (void *)unit_adjust_node_matrices, NULL, (void *)unit_dialogue_adopt_sound,
		(void *)callback_ignore_argument
	},
	&g_object_type_base,
	&g_object_type_unit
};
