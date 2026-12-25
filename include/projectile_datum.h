#ifndef PROJECTILE_DATUM_H
#define PROJECTILE_DATUM_H

#include "object_queries.h"
#include "object_tag_definitions.h"

/* What a guided projectile homes in on: an object, and its marker to aim at (NONE for the default one). */
struct s_projectile_target
{
	long object_index;
	short node_index;
	byte unknown06[2];
};

/* Projectile fields start at +0x12c. Object flag bit 3 (is_attached) marks underwater travel.
   Flag unknown2 records a hit with an upward normal component above 0.3 and unknown4 a speed below
   0.3 after impact. A failed penetration that becomes an attachment sets both flags too.
   unknown5 marks a running timer, unknown11 any hit and unknown13 a recorded stuck_to target.
   At tick end, action 0 does nothing, 1 requests detonation and 2 requests deletion.
   The speed field holds the damage range. */
struct s_projectile
{
	long tag_index;
	union
	{
		struct
		{
			struct
			{
				dword unknown0 : 1;
				dword unknown1 : 2;
				dword is_attached : 1;
				dword : 28;
			} object_flags;
			byte unknown08[0x14 - 0x8];
			long parent_object_index;
			byte unknown18[0x28 - 0x18];
			s_location location;
			point3f bounds_center;
			byte unknown3c[0x64 - 0x3c];
			point3f position;
			vector3f forward;
			vector3f up;
			vector3f linear_velocity;
			vector3f angular_velocity;
			byte unknowna0[0xaa - 0xa0];
			byte object_type;
			byte unknownab[0xc0 - 0xab];
			union { word rigid_body_flags; struct { byte unknownc0; byte motion_state_flags; }; };
			byte unknownc2[0xc4 - 0xc2];
			long firing_player_index;
			byte unknownc8[0xd4 - 0xc8];
			long simulation_index;
			byte unknownd8[0x11c - 0xd8];
			short attachment_states_size;
			short attachment_states_offset;
			byte unknown120[0x12c - 0x120];
		};
		struct
		{
			dword flags;
			byte unknown08[0x64 - 0x8];
			point3f position;
			byte unknown70[0xb8 - 0x70];
			long platform_index;
			byte unknownbc[0xc2 - 0xbc];
			short owner_team;
			long owner_player_index;
			long owner_object_index;
			byte unknowncc[0xd4 - 0xcc];
			long simulation_index;
			byte unknownd8[0xf0 - 0xd8];
			real shield_vitality;
			byte unknownf4[0x10a - 0xf4];
			word vitality_state_flags;
			byte unknown10c[0x12c - 0x10c];
		} object;
	};
	union
	{
		struct
		{
			struct
			{
				dword rotating : 1;
				dword is_tracer : 1;
				dword unknown2 : 1;
				dword is_attached : 1;
				dword unknown4 : 1;
				dword unknown5 : 1;
				dword was_combined : 1;
				dword unknown7 : 1;
				dword has_speed_override : 1;
				dword has_played_material_effects : 1;
				dword is_seat_grenade : 1;
				dword unknown11 : 1;
				dword has_detonated : 1;
				dword unknown13 : 1;
				dword is_resting_on_platform : 1;
				dword rotates_with_platform : 1;
				dword : 16;
			} flags;
			short action;
			short material_index;
			vector3f surface_normal;
			long ignore_object_index;
			s_projectile_target target;
			long attachment_index;
			byte unknown150[0x158 - 0x150];
			real lifetime_fraction;
			real lifetime_step;
			real arming_fraction;
			real arming_step;
			real distance_traveled;
			real speed_scale;
			real speed;
			vector3f rotation_axis;
			real rotation_sine;
			real rotation_cosine;
			real damage_scale;
			real guidance_angular_speed;
			real curve_speed;
			real curve_distance;
			point3f initial_position;
			long unknown1a4;
			short shot_id;
			short age_ticks;
		};
		struct
		{
			dword flags;
			short action;
			short material_index;
			vector3f surface_normal;
			long ignore_object_index;
			s_projectile_target target;
			long attachment_index;
			s_projectile_target stuck_to;
			byte unknown158[0x168 - 0x158];
			real distance_traveled;
			real unknown16c;
			real speed;
			byte unknown174[0x188 - 0x174];
			real damage_scale;
			byte unknown18c[0x1a8 - 0x18c];
			short shot_id;
		} projectile;
	};
};

/* In the projectile definition ('proj'), unknown0 aligns the projectile with its velocity and unknown4
   reduces impact damage with distance. The drifts flag advances flight one tick on launch. During guidance,
   unknown6 faces the aim point and unknown8 allows steering toward a target behind the projectile.
   The timer_start_condition values start the timer immediately (0), on a floor hit (1), near rest (2)
   or on any hit (3). Attachment also starts it. The fields initial_speed and final_speed give the
   damage ranges in air and water respectively. */
struct s_projectile_definition
{
	s_object_definition object;
	union
	{
		struct
		{
			union
			{
				dword flags;
				struct
				{
					dword unknown0 : 1;
					dword gravity : 1;
					dword uses_attachment_timer : 1;
					dword combines_attached_projectiles : 1;
					dword unknown4 : 1;
					dword drifts : 1;
					dword unknown6 : 1;
					dword disables_guidance_wander : 1;
					dword unknown8 : 1;
					dword uses_spiral_guidance : 1;
					dword difficulty_scaled : 1;
					dword : 21;
				} flag_bits;
			};
			short timer_start_condition;
			word impact_noise;
			byte unknownc4[4];
			real collision_radius;
			byte unknowncc[4];
			real hazard_radius;
			byte unknownd4[4];
			real maximum_fuse_time;
			real unknowndc;
			real maximum_range;
			word detonation_noise;
			short maximum_attached_count;
			byte unknowne8[4];
			long attached_effect_index;
			byte unknownf0[4];
			long airburst_effect_index;
			byte unknownf8[4];
			long detonation_effect_index;
			byte unknown100[4];
			long area_damage_index;
			byte unknown108[4];
			long direct_damage_index;
			byte unknown110[4];
			long attached_detonation_effect_index;
			byte unknown118[4];
			long attached_area_damage_index;
			byte unknown120[4];
			long detonation_sound_index;
			byte damage_reporting_type;
			byte unknown129[0x130 - 0x129];
			long attached_direct_damage_index;
			real airburst_probe_length;
			byte unknown138[4];
			long flyby_sound_index;
			byte unknown140[4];
			long material_effect_index;
			byte unknown148[4];
			long damage_effect_index;
			real seat_grenade_fuse_time;
			byte unknown154[4];
			long seat_grenade_area_damage_index;
			byte unknown15c[4];
			long seat_grenade_direct_damage_index;
			real gravity_scale;
			byte unknown168[4];
			real initial_speed;
			real underwater_gravity_scale;
			byte unknown174[0x178 - 0x174];
			real final_speed;
			real launch_speed;
			real terminal_speed;
			real minimum_guidance_angular_speed;
			real maximum_guidance_angular_speed;
			real acceleration_start_distance;
			byte unknown190[4];
			real inverse_acceleration_distance;
			real target_lead_factor;
			long material_response_count;
			byte *material_responses;
		};
		struct
		{
			dword flags;
			byte unknownc0[0xd8 - 0xc0];
			real maximum_fuse_time;
			real minimum_speed;
			byte unknowne0[0xec - 0xe0];
			long attached_effect_index;
			byte unknownf0[0x128 - 0xf0];
			byte damage_reporting_type;
			byte unknown129[0x144 - 0x129];
			long material_effect_index;
			byte unknown148[0x14c - 0x148];
			long damage_effect_index;
		} projectile;
	};
};

typedef char assert_projectile_target_size[(sizeof(s_projectile_target) == 0x8) ? 1 : -1];
typedef char assert_projectile_target_object_index[(offsetof(s_projectile_target, object_index) == 0x0) ? 1 : -1];
typedef char assert_projectile_target_node_index[(offsetof(s_projectile_target, node_index) == 0x4) ? 1 : -1];
typedef char assert_projectile_tag_index[(offsetof(s_projectile, tag_index) == 0x0) ? 1 : -1];
typedef char assert_projectile_parent_object_index[(offsetof(s_projectile, parent_object_index) == 0x14) ? 1 : -1];
typedef char assert_projectile_location[(offsetof(s_projectile, location) == 0x28) ? 1 : -1];
typedef char assert_projectile_bounds_center[(offsetof(s_projectile, bounds_center) == 0x30) ? 1 : -1];
typedef char assert_projectile_position[(offsetof(s_projectile, position) == 0x64) ? 1 : -1];
typedef char assert_projectile_forward[(offsetof(s_projectile, forward) == 0x70) ? 1 : -1];
typedef char assert_projectile_rigid_body_flags[(offsetof(s_projectile, rigid_body_flags) == 0xc0) ? 1 : -1];
typedef char assert_projectile_lifetime_fraction[(offsetof(s_projectile, lifetime_fraction) == 0x158) ? 1 : -1];
typedef char assert_projectile_distance_traveled[(offsetof(s_projectile, distance_traveled) == 0x168) ? 1 : -1];
typedef char assert_projectile_definition_flags[(offsetof(s_projectile_definition, flags) == 0xbc) ? 1 : -1];
typedef char assert_projectile_definition_hazard_radius[(offsetof(s_projectile_definition, hazard_radius) == 0xd0) ? 1 : -1];
typedef char assert_projectile_size[(sizeof(s_projectile) == 0x1ac) ? 1 : -1];
typedef char assert_projectile_material_index[(offsetof(s_projectile, material_index) == 0x132) ? 1 : -1];
typedef char assert_projectile_surface_normal[(offsetof(s_projectile, surface_normal) == 0x134) ? 1 : -1];
typedef char assert_projectile_ignore_object_index[(offsetof(s_projectile, ignore_object_index) == 0x140) ? 1 : -1];
typedef char assert_projectile_lifetime_step[(offsetof(s_projectile, lifetime_step) == 0x15c) ? 1 : -1];
typedef char assert_projectile_arming_step[(offsetof(s_projectile, arming_step) == 0x164) ? 1 : -1];
typedef char assert_projectile_speed_scale[(offsetof(s_projectile, speed_scale) == 0x16c) ? 1 : -1];
typedef char assert_projectile_damage_scale[(offsetof(s_projectile, damage_scale) == 0x188) ? 1 : -1];
typedef char assert_projectile_guidance_angular_speed[(offsetof(s_projectile, guidance_angular_speed) == 0x18c) ? 1 : -1];
typedef char assert_projectile_curve_speed[(offsetof(s_projectile, curve_speed) == 0x190) ? 1 : -1];
typedef char assert_projectile_initial_position[(offsetof(s_projectile, initial_position) == 0x198) ? 1 : -1];
typedef char assert_projectile_unknown1a4[(offsetof(s_projectile, unknown1a4) == 0x1a4) ? 1 : -1];
typedef char assert_projectile_shot_id[(offsetof(s_projectile, shot_id) == 0x1a8) ? 1 : -1];
typedef char assert_projectile_age_ticks[(offsetof(s_projectile, age_ticks) == 0x1aa) ? 1 : -1];
typedef char assert_projectile_definition_size[(sizeof(s_projectile_definition) == 0x1a4) ? 1 : -1];
typedef char assert_projectile_definition_collision_radius[(offsetof(s_projectile_definition, collision_radius) == 0xc8) ? 1 : -1];
typedef char assert_projectile_definition_maximum_fuse_time[(offsetof(s_projectile_definition, maximum_fuse_time) == 0xd8) ? 1 : -1];
typedef char assert_projectile_definition_detonation_noise[(offsetof(s_projectile_definition, detonation_noise) == 0xe4) ? 1 : -1];
typedef char assert_projectile_definition_maximum_attached_count[(offsetof(s_projectile_definition, maximum_attached_count) == 0xe6) ? 1 : -1];
typedef char assert_projectile_definition_attached_effect_index[(offsetof(s_projectile_definition, attached_effect_index) == 0xec) ? 1 : -1];
typedef char assert_projectile_definition_airburst_effect_index[(offsetof(s_projectile_definition, airburst_effect_index) == 0xf4) ? 1 : -1];
typedef char assert_projectile_definition_detonation_effect_index[(offsetof(s_projectile_definition, detonation_effect_index) == 0xfc) ? 1 : -1];
typedef char assert_projectile_definition_area_damage_index[(offsetof(s_projectile_definition, area_damage_index) == 0x104) ? 1 : -1];
typedef char assert_projectile_definition_direct_damage_index[(offsetof(s_projectile_definition, direct_damage_index) == 0x10c) ? 1 : -1];
typedef char assert_projectile_definition_attached_detonation_effect_index[(offsetof(s_projectile_definition, attached_detonation_effect_index) == 0x114) ? 1 : -1];
typedef char assert_projectile_definition_attached_area_damage_index[(offsetof(s_projectile_definition, attached_area_damage_index) == 0x11c) ? 1 : -1];
typedef char assert_projectile_definition_detonation_sound_index[(offsetof(s_projectile_definition, detonation_sound_index) == 0x124) ? 1 : -1];
typedef char assert_projectile_definition_damage_reporting_type[(offsetof(s_projectile_definition, damage_reporting_type) == 0x128) ? 1 : -1];
typedef char assert_projectile_definition_attached_direct_damage_index[(offsetof(s_projectile_definition, attached_direct_damage_index) == 0x130) ? 1 : -1];
typedef char assert_projectile_definition_airburst_probe_length[(offsetof(s_projectile_definition, airburst_probe_length) == 0x134) ? 1 : -1];
typedef char assert_projectile_definition_material_effect_index[(offsetof(s_projectile_definition, material_effect_index) == 0x144) ? 1 : -1];
typedef char assert_projectile_definition_damage_effect_index[(offsetof(s_projectile_definition, damage_effect_index) == 0x14c) ? 1 : -1];
typedef char assert_projectile_definition_seat_grenade_fuse_time[(offsetof(s_projectile_definition, seat_grenade_fuse_time) == 0x150) ? 1 : -1];
typedef char assert_projectile_definition_seat_grenade_area_damage_index[(offsetof(s_projectile_definition, seat_grenade_area_damage_index) == 0x158) ? 1 : -1];
typedef char assert_projectile_definition_seat_grenade_direct_damage_index[(offsetof(s_projectile_definition, seat_grenade_direct_damage_index) == 0x160) ? 1 : -1];
typedef char assert_projectile_definition_minimum_guidance_angular_speed[(offsetof(s_projectile_definition, minimum_guidance_angular_speed) == 0x184) ? 1 : -1];
typedef char assert_projectile_definition_maximum_guidance_angular_speed[(offsetof(s_projectile_definition, maximum_guidance_angular_speed) == 0x188) ? 1 : -1];
typedef char assert_projectile_definition_target_lead_factor[(offsetof(s_projectile_definition, target_lead_factor) == 0x198) ? 1 : -1];

#endif
