/* Describes bullets, rockets and grenades in the object pool and the tags they share.
   Start with s_projectile for a live shot, its target, motion and timers. Its named object
   and projectile views cover the same bytes as the fields above them.
   See s_projectile_definition for speeds, damage and responses to different surfaces. */

#ifndef PROJECTILE_DATUM_H
#define PROJECTILE_DATUM_H

#include "object_queries.h"
#include "object_tag_definitions.h"
#include "layout_checks.h"

/* The projectile flags in s_projectile. A failed attempt to pass through a surface can set both
   hit_floor and near_rest when the shot sticks instead. */
enum e_projectile_flag_bit
{
	_projectile_rotating_bit = 0,
	_projectile_tracer_bit = 1,
	_projectile_hit_floor_bit = 2,
	_projectile_attached_bit = 3,
	_projectile_near_rest_bit = 4,
	_projectile_timer_started_bit = 5,
	_projectile_combined_bit = 6,
	_projectile_attachment_limit_reached_bit = 7,
	_projectile_speed_override_bit = 8,
	_projectile_skips_material_effects_bit = 9,
	_projectile_seat_grenade_bit = 10,
	_projectile_hit_bit = 11,
	_projectile_detonated_bit = 12,
	_projectile_saved_hit_target_bit = 13,
	_projectile_resting_on_platform_bit = 14,
	_projectile_rotates_with_platform_bit = 15
};

enum
{
	k_projectile_rotating = 1 << _projectile_rotating_bit,
	k_projectile_attached = 1 << _projectile_attached_bit,
	k_projectile_attachment_limit_reached = 1 << _projectile_attachment_limit_reached_bit,
	k_projectile_speed_override = 1 << _projectile_speed_override_bit
};

/* Bits of s_projectile_definition::flags that the code tests by number. flag_bits names more of them. */
enum e_projectile_definition_flag_bit
{
	_projectile_align_to_velocity_bit = 0,
	_projectile_scale_damage_by_distance_bit = 4,
	_projectile_flies_at_launch_bit = 5,
	_projectile_face_aim_point_bit = 6,
	_projectile_guide_behind_bit = 8
};

/* The target that a guided shot steers toward, or the object and node that a shot struck.
   Guidance uses a model target. A shot whose definition has flies_at_launch flies one tick as soon
   as it is fired. It can save the object and node for the weapon's fire event only if the first hit
   of a tick is on a replicated object. Later hits cannot replace it.
   weapons.cpp writes this target as s_shot_target with implicit padding to match the original's code. */
struct s_projectile_target
{
	long object_index;  /* NONE when there is no guidance target. */
	union
	{
		short marker_index; /* Index into the model targets. NONE aims at the body marker. */
		short node_index;   /* Node on the object struck. */
	};
	byte unknown06[2];
};

/* One live shot. The object fields up to the projectile flags also appear in s_object_common_datum.
   Collision handling reads the same bytes through the named object and projectile views. */
struct s_projectile
{
	long tag_index;  /* Index of the s_projectile_definition. */
	union
	{
		struct
		{
			struct
			{
				dword hidden : 1;
				dword unknown1 : 2;
				dword is_underwater : 1;
				dword : 28;
			} object_flags;
			byte unknown08[0x14 - 0x8];
			long parent_object_index;  /* NONE while unparented. */
			byte unknown18[0x28 - 0x18];
			s_location location;
			point3f bounds_center;
			byte unknown3c[0x64 - 0x3c];
			point3f position;
			vector3f forward;
			vector3f up;
			vector3f linear_velocity;  /* World units per second, including inherited motion. */
			vector3f angular_velocity;  /* Radians per second about the spin axis. */
			byte unknowna0[0xaa - 0xa0];
			byte object_type;
			byte unknownab[0xc0 - 0xab];
			union
			{
				word rigid_body_flags;
				struct
				{
					byte rigid_body_flags_low;
					byte motion_state_flags;
				};
			};
			byte owner_team_bytes[sizeof(short)];
			long firing_player_index;  /* NONE for a shot without a player. */
			byte unknownc8[0xd4 - 0xc8];
			long replication_entity_index;  /* The entity that stands for the shot on the network, or NONE. */
			byte unknownd8[0x11c - 0xd8];
			short attachment_states_size;  /* Size in bytes of the attachment slots. */
			short attachment_states_offset;  /* Byte offset from the start of the object. */
			byte unknown120[0x12c - 0x120];
		};
		struct
		{
			dword flags;
			byte unknown08[0x64 - 0x8];
			point3f position;
			byte unknown70[0xb8 - 0x70];
			long platform_index;  /* Moving support, or NONE. */
			byte unknownbc[0xc2 - 0xbc];
			short owner_team;
			long owner_player_index;
			long owner_object_index;
			byte unknowncc[0xd4 - 0xcc];
			long replication_entity_index;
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
				dword hit_floor : 1;
				dword is_attached : 1;
				dword near_rest : 1;
				dword timer_started : 1;
				dword was_combined : 1;
				dword attachment_limit_reached : 1;
				dword has_speed_override : 1;
				dword skips_material_effects : 1;
				dword is_seat_grenade : 1;
				dword has_hit : 1;
				dword has_detonated : 1;
				dword has_saved_hit_target : 1;
				dword is_resting_on_platform : 1;
				dword rotates_with_platform : 1;
				dword : 16;
			} flags;
			short action;  /* Continue, detonate or remove, in increasing priority. */
			short material_index;  /* Starts at g_surface_material_none. */
			vector3f surface_normal;
			/* Starts at the shooter's root. A hit clears it or sets it to the object pierced. */
			long ignore_object_index;
			s_projectile_target target;
			long attachment_index;  /* First contrail slot, or NONE. */
			byte saved_hit_target_bytes[sizeof(s_projectile_target)];  /* projectile.saved_hit_target below. */
			real lifetime_fraction;  /* At 1 the fuse requests detonation. */
			real lifetime_step;  /* Fraction added per tick once the fuse starts. */
			real arming_fraction;  /* A pending detonation waits for 1 unless arming_step is zero. */
			real arming_step;  /* Fraction per tick. Zero arms immediately. */
			real distance_traveled;  /* World units flown, excluding the step that sticks. */
			real speed_scale;  /* Multiplies launch and terminal speeds for the player or difficulty. */
			real damage_range;  /* Distance in air or water at which damage scaled by distance falls to zero. */
			vector3f rotation_axis;  /* Shots aligned to velocity spin about forward instead. */
			real rotation_sine;
			real rotation_cosine;
			real damage_scale;
			real guidance_angular_speed;  /* Turn rate in radians per second. */
			real curve_speed;  /* Speed along the acceleration curve before inherited motion. */
			real curve_distance;  /* Distance accumulated from curve_speed alone. */
			point3f initial_position;
			long weapon_definition_index;  /* Set by the firing weapon, otherwise NONE. */
			short shot_id;  /* Copied into damage reports. Starts at NONE. */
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
			s_projectile_target saved_hit_target;  /* Valid when has_saved_hit_target is set. */
			byte fuse_and_arming[0x168 - 0x158];
			real distance_traveled;
			real speed_scale;
			real damage_range;
			byte rotation[0x188 - 0x174];
			real damage_scale;
			/* From guidance_angular_speed through weapon_definition_index above. */
			byte guidance_through_weapon[0x1a8 - 0x18c];
			short shot_id;
		} projectile;
	};
};

/* A projectile tag shared by all shots of this kind. Distances are in world units, speeds in units
   per second and fuse times in seconds. Effect, damage and sound indices can be NONE. */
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
					dword align_to_velocity : 1;
					dword aims_with_gravity : 1;  /* Only for aiming. Flight applies gravity_scale without it. */
					dword uses_attachment_timer : 1;
					dword combines_attached_projectiles : 1;
					dword scale_damage_by_distance : 1;
					dword flies_at_launch : 1;  /* Flies one tick as soon as it is fired. */
					dword face_aim_point : 1;
					dword disables_guidance_wander : 1;
					dword guide_behind : 1;
					dword uses_spiral_guidance : 1;
					dword difficulty_scaled : 1;
					dword : 21;
				} flag_bits;
			};
			/* The fuse starts at once or waits for a floor hit, near rest or any hit.
			   Attachment always starts it. */
			short timer_start_condition;
			word impact_noise;  /* Noise type reported to nearby actors. */
			byte unknownc4[4];
			/* If a player's shot misses, test for objects this far to either side of its path. */
			real collision_radius;
			real arming_seconds;
			/* Actors use this danger radius. Spawn selection only tests that it is positive. */
			real hazard_radius;
			real minimum_fuse_time;  /* Flight fuse when uses_attachment_timer is set. */
			real maximum_fuse_time;  /* Fuse after sticking. Otherwise the two times bound a random fuse. */
			real minimum_speed;  /* Slower shots request detonation after a non-sticking hit. */
			real maximum_range;  /* Zero disables the range limit. */
			word detonation_noise;
			/* How many matching shots combine when more than this many stick to a living biped.
			   Zero disables combining. Campaign players are exempt. */
			short maximum_attached_count;
			byte unknowne8[4];
			long attached_effect_index;
			byte unknownf0[4];
			long airburst_effect_index;
			byte unknownf8[4];
			long detonation_effect_index;
			byte unknown100[4];
			long detonation_area_damage_index;
			byte unknown108[4];
			long detonation_direct_damage_index;  /* Dealt to the object the shot is stuck to. */
			byte unknown110[4];
			long combined_detonation_effect_index;
			byte unknown118[4];
			long combined_area_damage_index;  /* Area damage when stuck shots go off as one. */
			byte unknown120[4];
			long detonation_sound_index;
			byte damage_reporting_type;
			byte unknown129[0x130 - 0x129];
			long combined_direct_damage_index;  /* Dealt then to the object that they are stuck to. */
			real airburst_probe_length;  /* Zero skips the search for a nearby surface. */
			byte unknown138[4];
			long flyby_sound_index;
			byte unknown140[4];
			long material_effect_index;
			byte unknown148[4];
			long impact_damage_index;  /* Damage to a struck object or breakable surface. Distributed clients skip it. */
			real seat_grenade_fuse_time;
			byte unknown154[4];
			long seat_grenade_area_damage_index;
			byte unknown15c[4];
			long seat_grenade_direct_damage_index;
			real gravity_scale;  /* Multiplier of gravity in air. */
			byte unknown168[4];
			real air_damage_range;
			real underwater_gravity_scale;
			byte unknown174[0x178 - 0x174];
			real water_damage_range;
			real launch_speed;
			real terminal_speed;
			real minimum_guidance_angular_speed;  /* Turn rates are in radians per second. */
			real maximum_guidance_angular_speed;
			real acceleration_start_distance;
			byte unknown190[4];
			real inverse_acceleration_distance;  /* Converts distance along the curve to a fraction. */
			real target_lead_factor;  /* Fraction of predicted travel to lead by when positive. */
			long material_response_count;
			byte *material_responses;  /* Array of s_projectile_material_response. */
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
			long impact_damage_index;
		} projectile;
	};
};

CHECK_SIZE(s_projectile_target, 0x8);
CHECK_OFFSET(s_projectile_target, object_index, 0x0);
CHECK_OFFSET(s_projectile_target, marker_index, 4);
CHECK_OFFSET(s_projectile_target, node_index, 0x4);

CHECK_SIZE(s_projectile, 0x1ac);
CHECK_OFFSET(s_projectile, tag_index, 0x0);
CHECK_OFFSET(s_projectile, parent_object_index, 0x14);
CHECK_OFFSET(s_projectile, location, 0x28);
CHECK_OFFSET(s_projectile, bounds_center, 0x30);
CHECK_OFFSET(s_projectile, position, 0x64);
CHECK_OFFSET(s_projectile, forward, 0x70);
CHECK_OFFSET(s_projectile, rigid_body_flags, 0xc0);
CHECK_OFFSET(s_projectile, material_index, 0x132);
CHECK_OFFSET(s_projectile, surface_normal, 0x134);
CHECK_OFFSET(s_projectile, ignore_object_index, 0x140);
CHECK_OFFSET(s_projectile, target, 0x144);
CHECK_OFFSET(s_projectile, projectile.saved_hit_target, 0x150);
CHECK_OFFSET(s_projectile, lifetime_fraction, 0x158);
CHECK_OFFSET(s_projectile, lifetime_step, 0x15c);
CHECK_OFFSET(s_projectile, arming_step, 0x164);
CHECK_OFFSET(s_projectile, distance_traveled, 0x168);
CHECK_OFFSET(s_projectile, speed_scale, 0x16c);
CHECK_OFFSET(s_projectile, projectile.speed_scale, 0x16c);
CHECK_OFFSET(s_projectile, damage_scale, 0x188);
CHECK_OFFSET(s_projectile, guidance_angular_speed, 0x18c);
CHECK_OFFSET(s_projectile, curve_speed, 0x190);
CHECK_OFFSET(s_projectile, initial_position, 0x198);
CHECK_OFFSET(s_projectile, weapon_definition_index, 0x1a4);
CHECK_OFFSET(s_projectile, shot_id, 0x1a8);
CHECK_OFFSET(s_projectile, age_ticks, 0x1aa);

CHECK_SIZE(s_projectile_definition, 0x1a4);
CHECK_OFFSET(s_projectile_definition, flags, 0xbc);
CHECK_OFFSET(s_projectile_definition, collision_radius, 0xc8);
CHECK_OFFSET(s_projectile_definition, arming_seconds, 0xcc);
CHECK_OFFSET(s_projectile_definition, hazard_radius, 0xd0);
CHECK_OFFSET(s_projectile_definition, minimum_fuse_time, 0xd4);
CHECK_OFFSET(s_projectile_definition, maximum_fuse_time, 0xd8);
CHECK_OFFSET(s_projectile_definition, minimum_speed, 0xdc);
CHECK_OFFSET(s_projectile_definition, detonation_noise, 0xe4);
CHECK_OFFSET(s_projectile_definition, maximum_attached_count, 0xe6);
CHECK_OFFSET(s_projectile_definition, attached_effect_index, 0xec);
CHECK_OFFSET(s_projectile_definition, airburst_effect_index, 0xf4);
CHECK_OFFSET(s_projectile_definition, detonation_effect_index, 0xfc);
CHECK_OFFSET(s_projectile_definition, detonation_area_damage_index, 0x104);
CHECK_OFFSET(s_projectile_definition, detonation_direct_damage_index, 0x10c);
CHECK_OFFSET(s_projectile_definition, combined_detonation_effect_index, 0x114);
CHECK_OFFSET(s_projectile_definition, combined_area_damage_index, 0x11c);
CHECK_OFFSET(s_projectile_definition, detonation_sound_index, 0x124);
CHECK_OFFSET(s_projectile_definition, damage_reporting_type, 0x128);
CHECK_OFFSET(s_projectile_definition, combined_direct_damage_index, 0x130);
CHECK_OFFSET(s_projectile_definition, airburst_probe_length, 0x134);
CHECK_OFFSET(s_projectile_definition, material_effect_index, 0x144);
CHECK_OFFSET(s_projectile_definition, impact_damage_index, 0x14c);
CHECK_OFFSET(s_projectile_definition, seat_grenade_fuse_time, 0x150);
CHECK_OFFSET(s_projectile_definition, seat_grenade_area_damage_index, 0x158);
CHECK_OFFSET(s_projectile_definition, seat_grenade_direct_damage_index, 0x160);
CHECK_OFFSET(s_projectile_definition, minimum_guidance_angular_speed, 0x184);
CHECK_OFFSET(s_projectile_definition, maximum_guidance_angular_speed, 0x188);
CHECK_OFFSET(s_projectile_definition, target_lead_factor, 0x198);

#endif
