/* Defines the tags (records of the map's game data) for objects, items, units, bipeds and creatures.
   Start at s_object_definition for the fields common to every object. Item, unit and creature tags
   start with those fields. Biped tags start with the complete unit tag. See s_unit_definition and
   s_biped_definition for the complete records and their member types for the fields each adds.
   Offsets with a plus sign are relative to the enclosing record. */

#ifndef OBJECT_TAG_DEFINITIONS_H
#define OBJECT_TAG_DEFINITIONS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "tag_links.h"
#include "layout_checks.h"
#include "units.h"

enum { k_spawned_actor_count_bounds = 2 };

/* The renderer uses the object's change colors when this bit is set in runtime_flags. */
enum { k_object_shows_change_colors_flag = 1 << 0 };

/* A bit of s_object_ai_properties.flags_low: actors may take cover behind the object. */
enum { k_object_ai_allows_cover_flag = 1 << 2 };

/* Actors check the first AI entry of the object tag before shooting a blocker or jumping over it. */
struct s_object_ai_properties
{
	byte flags_low; /* Bit 0 allows shooting a blocker, bit 1 marks it destructible, bit 2 allows cover. */
	byte unknown01[3]; /* s_obstacle_ai_properties reads the first two bytes of the record as a word. */
	long dialogue_kind_name;
	byte unknown08[4];
	short obstacle_priority; /* An actor compares this with the priorities it can ignore, smash or jump over. Zero uses the physics component's maximum body level. */
	short size; /* Positive values select a jump height class. */
};
CHECK_SIZE(s_object_ai_properties, 0x10);
CHECK_OFFSET(s_object_ai_properties, dialogue_kind_name, 4);
CHECK_OFFSET(s_object_ai_properties, obstacle_priority, 0xc);
CHECK_OFFSET(s_object_ai_properties, size, 0xe);

/* Every object tag starts with the 0xbc bytes of the object definition ('obje'). */
struct s_object_definition
{
	union
	{
		short object_type;                              /* 0x00 */
		byte object_type_low;
	};
	union
	{
		/* Bit 1 takes several light samples, 3 excludes the object from path obstacles and 4 uses the
		   parent's markers. Bit 9 scales attachments with the object. Bit 12 uses the dynamic light
		   sphere to select map clusters. */
		word flags;                                     /* 0x02 */
		byte flags_low;
		struct
		{
			word : 6;
			word carries_objects : 1;                   /* can carry other objects */
			word rotates_riders : 1;                   /* riders can turn with the platform */
			word : 5;
			word suppresses_effect_objects : 1;         /* in large matches its effects create no objects */
			word : 2;
		};
	};
	real cull_radius;                                   /* 0x04, world units */
	point3f bounding_offset;                            /* 0x08 */
	real acceleration_scale;                            /* 0x14 */
	short lightmap_shadow_mode;                         /* 0x18, own shadow: 0 bipeds and vehicles only, 2 always, others none */
	byte impact_sound_size;                             /* 0x1a, size class 0 to 2 for impact sounds and effects */
	byte pad_1b[1];
	union
	{
		dword runtime_flags;                            /* 0x1c */
		byte runtime_flags_low;                         /* tint test in object_render_state_update_colors */
	};
	real dynamic_light_sphere_radius;                   /* 0x20 */
	point3f dynamic_light_sphere_offset;                /* 0x24 */
	long default_model_variant;                         /* 0x30 */
	union
	{
		s_tag_reference model;                          /* 0x34, 'hlmt' */
		struct
		{
			byte pad_34[4];
			long model_tag_index;                       /* 0x38, model.tag_index or NONE */
		};
	};
	s_tag_reference crate_object;                       /* 0x3c */
	s_tag_reference modifier_shader;                    /* 0x44 */
	s_tag_reference creation_effect;                    /* 0x4c */
	s_tag_reference footstep_effects;                   /* 0x54, 'foot' */
	s_tag_array ai_properties;                          /* 0x5c, s_object_ai_properties */
	s_tag_array functions;                              /* 0x64, s_object_function_definition in object_regions.h, 0x20 bytes each */
	real apply_collision_damage_scale;                  /* 0x6c */
	real_bounds transferred_force_bounds;               /* 0x70 */
	real_bounds transferred_damage_scale;               /* 0x78 */
	real_bounds contact_impulse_bounds;                 /* 0x80 */
	real_bounds contact_damage_scale;                   /* 0x88 */
	short hud_text_message_index;                       /* 0x90 */
	byte pad_92[2];
	/* Marker lookup keeps a flat count and pointer in s_object_attachment_definitions for the original read order. */
	s_tag_array attachments;                            /* 0x94, s_attachment_definition */
	s_tag_array widgets;                                /* 0x9c, tag references */
	s_tag_array old_functions;                          /* 0xa4, 0x50-byte elements */
	s_tag_array tint_sets;                              /* 0xac, s_tint_set in object_base_type.cpp, 0x10 bytes each */
	s_tag_array preload_list;                           /* 0xb4, s_predicted_resource */
};
CHECK_OFFSET(s_object_definition, object_type, 0x0);
CHECK_OFFSET(s_object_definition, object_type_low, 0x0);
CHECK_OFFSET(s_object_definition, flags_low, 0x2);
CHECK_OFFSET(s_object_definition, flags, 0x2);
CHECK_OFFSET(s_object_definition, acceleration_scale, 0x14);
CHECK_OFFSET(s_object_definition, impact_sound_size, 0x1a);
CHECK_OFFSET(s_object_definition, runtime_flags_low, 0x1c);
CHECK_OFFSET(s_object_definition, model.tag_index, 0x38);
CHECK_OFFSET(s_object_definition, model_tag_index, 0x38);
CHECK_OFFSET(s_object_definition, creation_effect.tag_index, 0x50);
CHECK_OFFSET(s_object_definition, footstep_effects.tag_index, 0x58);
CHECK_OFFSET(s_object_definition, attachments.count, 0x94);
CHECK_OFFSET(s_object_definition, attachments.address, 0x98);
CHECK_OFFSET(s_object_definition, preload_list, 0xb4);
CHECK_SIZE(s_object_definition, 0xbc);

/* Weapon, equipment and garbage tags start with this item tag. */
struct s_item_definition
{
	s_object_definition object;
	union
	{
		dword flags; /* Bits 0 and 2 are named in items.cpp. */
		byte flags_low;
		struct
		{
			dword : 1;
			dword detonates_on_impulse : 1;
			dword : 30;
		};
	};
	byte unknown0c0[4];
	real scale_multiplayer;
	real scale;
	/* The first five prompts offer a weapon to the main hand, to the second hand or to either.
	   The last two prompts offer a spare weapon or a trade with an ally. */
	long pickup_prompt;
	long swap_prompt;
	long pickup_or_second_hand_prompt;
	long swap_or_second_hand_prompt;
	long second_hand_prompt;
	/* Pickup messages. The last two follow the number of items or rounds picked up. Further pickups can add
	   to that number while the matching message is active and its count has not expired. */
	long message;
	long singular_message;
	long plural_message;
	long switch_prompt;
	long trade_prompt;
	byte unknown0f4[0xfc - 0xf4];
	s_tag_reference impact_sound;
	s_tag_array bitmaps;
	s_tag_reference detonation_damage;
	/* The countdown to detonation lasts a random number of seconds between these. */
	real delay_lower;
	real delay_upper;
	s_tag_reference countdown_effect;
	s_tag_reference detonation_effect;
};
CHECK_OFFSET(s_item_definition, flags, 0xbc);
CHECK_OFFSET(s_item_definition, scale_multiplayer, 0xc4);
CHECK_OFFSET(s_item_definition, scale, 0xc8);
CHECK_OFFSET(s_item_definition, message, 0xe0);
CHECK_OFFSET(s_item_definition, trade_prompt, 0xf0);
CHECK_OFFSET(s_item_definition, impact_sound.tag_index, 0x100);
CHECK_OFFSET(s_item_definition, bitmaps, 0x104);
CHECK_OFFSET(s_item_definition, detonation_damage.tag_index, 0x110);
CHECK_OFFSET(s_item_definition, delay_lower, 0x114);
CHECK_OFFSET(s_item_definition, delay_upper, 0x118);
CHECK_OFFSET(s_item_definition, countdown_effect.tag_index, 0x120);
CHECK_OFFSET(s_item_definition, detonation_effect.tag_index, 0x128);
CHECK_SIZE(s_item_definition, 0x12c);

/* ---- unit ('unit', 0x1ec bytes) ---- */

/* The unit tag supplies damage effects for boarding a vehicle and for melee attacks. */
struct s_unit_boarding_melee
{
	s_tag_reference boarding_melee_damage;              /* +0x00 */
	s_tag_reference boarding_melee_response;            /* +0x08 */
	s_tag_reference landing_melee_damage;               /* +0x10 */
	s_tag_reference flurry_melee_damage;                /* +0x18 */
	s_tag_reference obstacle_smash_damage;              /* +0x20 */
};
CHECK_SIZE(s_unit_boarding_melee, 0x28);

/* Unit boost multiplies speed at peak power. Rise, peak, fall and cooldown times are in seconds. */
struct s_unit_boost
{
	real boost_peak_power;                              /* +0x00 */
	real boost_rise_time;                               /* +0x04 */
	real boost_peak_time;                               /* +0x08 */
	real boost_fall_time;                               /* +0x0c */
	real dead_time;                                     /* +0x10, cooldown after a full boost */
};
CHECK_SIZE(s_unit_boost, 0x14);

/* The unit animation layers use these weights to blend mouth movement in and out. */
struct s_unit_definition_lipsync
{
	real attack_weight;                                 /* +0x00 */
	real decay_weight;                                  /* +0x04 */
};
CHECK_SIZE(s_unit_definition_lipsync, 0x8);

/* The unit fields follow the common object definition. */
struct s_unit_struct_definition
{
	union
	{
		dword flags;                                    /* 0xbc, bits named in unit_object_type.cpp and bipeds.cpp */
		struct
		{
			dword : 5;
			dword hides_attached_items : 1;
			dword : 26;
		};
	};
	short default_team;                                 /* 0xc0 */
	short constant_sound_volume;                        /* 0xc2 */
	s_tag_reference integrated_light_toggle;            /* 0xc4 */
	real camera_view_angle;                             /* 0xcc, radians */
	real camera_stiffness;                              /* 0xd0 */
	s_unit_definition_camera camera_settings;           /* 0xd4 */
	s_unit_seat_acceleration acceleration;              /* 0xf0 */
	/* A ping is a flinch from damage. Body damage above the hard threshold gives a hard flinch. Body or shield
	   damage above the soft threshold gives a soft one. A character's own thresholds replace these. Once
	   a flinch has played for longer than its interrupt time, in seconds, another can start over it. */
	real soft_ping_threshold;                           /* 0x104 */
	real soft_ping_interrupt_time;                      /* 0x108 */
	real hard_ping_threshold;                           /* 0x10c */
	real hard_ping_interrupt_time;                      /* 0x110 */
	real hard_death_threshold;                          /* 0x114 */
	real feign_death_threshold;                         /* 0x118 */
	real feign_death_time;                              /* 0x11c */
	real distance_of_evade_anim;                        /* 0x120 */
	real distance_of_dive_anim;                         /* 0x124 */
	real stunned_movement_threshold;                    /* 0x128 */
	real feign_death_chance;                            /* 0x12c */
	real feign_repeat_chance;                           /* 0x130 */
	s_tag_reference spawned_turret_character;           /* 0x134 */
	short spawned_actor_count[k_spawned_actor_count_bounds]; /* 0x13c, lower and upper */
	real spawned_velocity;                              /* 0x140 */
	real aiming_velocity_maximum;                       /* 0x144 */
	real aiming_acceleration_maximum;                   /* 0x148 */
	real casual_aiming_modifier;                        /* 0x14c */
	real looking_velocity_maximum;                      /* 0x150 */
	real looking_acceleration_maximum;                  /* 0x154 */
	long right_hand_marker_name;                        /* 0x158 */
	long left_hand_marker_name;                         /* 0x15c */
	long preferred_gun_marker_name;                     /* 0x160, on the weapon */
	/* For preferred_gun_marker_name above, zero, NONE or a missing marker selects the weapon's own hand marker. */
	s_tag_reference melee_damage;                       /* 0x164 */
	s_unit_boarding_melee boarding_melee;               /* 0x16c */
	short motion_sensor_blip_size;                      /* 0x194 */
	byte pad_196[2];
	s_tag_array postures;                               /* 0x198 */
	s_tag_array new_hud_interfaces;                     /* 0x1a0, tag references */
	s_tag_array dialogue_variants;                      /* 0x1a8 */
	real grenade_velocity;                              /* 0x1b0 */
	short grenade_type;                                 /* 0x1b4 */
	short grenade_count;                                /* 0x1b6 */
	s_tag_array powered_seats;                          /* 0x1b8 */
	s_tag_array weapons;                                /* 0x1c0, tag references */
	s_tag_array seats;                                  /* 0x1c8, s_unit_seat_definition (units.h) */
	s_unit_boost boost;                                 /* 0x1d0 */
	s_unit_definition_lipsync lipsync;                  /* 0x1e4 */
};

/* Vehicle and biped tags both start with this unit tag. */
struct s_unit_definition
{
	s_object_definition object;                         /* 0x00 */
	s_unit_struct_definition unit;                      /* 0xbc */
};
CHECK_SIZE(s_unit_struct_definition, 0x1ec - 0xbc);
CHECK_OFFSET(s_unit_definition, unit.flags, 0xbc);
CHECK_OFFSET(s_unit_definition, unit.default_team, 0xc0);
CHECK_OFFSET(s_unit_definition, unit.acceleration, 0xf0);
CHECK_OFFSET(s_unit_definition, unit.soft_ping_threshold, 0x104);
CHECK_OFFSET(s_unit_definition, unit.hard_ping_threshold, 0x10c);
CHECK_OFFSET(s_unit_definition, unit.hard_death_threshold, 0x114);
CHECK_OFFSET(s_unit_definition, unit.right_hand_marker_name, 0x158);
CHECK_OFFSET(s_unit_definition, unit.left_hand_marker_name, 0x15c);
CHECK_OFFSET(s_unit_definition, unit.preferred_gun_marker_name, 0x160);
CHECK_OFFSET(s_unit_definition, unit.melee_damage.tag_index, 0x168);
CHECK_OFFSET(s_unit_definition, unit.boarding_melee.boarding_melee_damage.tag_index, 0x170);
CHECK_OFFSET(s_unit_definition, unit.boarding_melee.landing_melee_damage.tag_index, 0x180);
CHECK_OFFSET(s_unit_definition, unit.boarding_melee.flurry_melee_damage.tag_index, 0x188);
CHECK_OFFSET(s_unit_definition, unit.new_hud_interfaces, 0x1a0);
CHECK_OFFSET(s_unit_definition, unit.powered_seats.count, 0x1b8);
CHECK_OFFSET(s_unit_definition, unit.powered_seats.address, 0x1bc);
CHECK_OFFSET(s_unit_definition, unit.weapons.count, 0x1c0);
CHECK_OFFSET(s_unit_definition, unit.weapons.address, 0x1c4);
CHECK_OFFSET(s_unit_definition, unit.seats.count, 0x1c8);
CHECK_OFFSET(s_unit_definition, unit.seats.address, 0x1cc);
CHECK_OFFSET(s_unit_definition, unit.boost.boost_peak_power, 0x1d0);
CHECK_OFFSET(s_unit_definition, unit.boost.boost_rise_time, 0x1d4);
CHECK_OFFSET(s_unit_definition, unit.boost.boost_peak_time, 0x1d8);
CHECK_OFFSET(s_unit_definition, unit.boost.boost_fall_time, 0x1dc);
CHECK_OFFSET(s_unit_definition, unit.boost.dead_time, 0x1e0);
CHECK_SIZE(s_unit_definition, 0x1ec);

/* ---- biped ('bipd', 0x314 bytes) ---- */

/* The biped tag sets the flags and distance for target lock. Bit 0 of flags lets a weapon lock on.
   Bit 1 lets a charged shot home on the biped while it has shields, bit 2 at any time. */
struct s_biped_definition_lock_on
{
	dword flags;                                        /* +0x00 */
	real lock_on_distance;                              /* +0x04 */
};
CHECK_SIZE(s_biped_definition_lock_on, 0x8);

/* Slope limits for movement on the ground, and the speed scales for going downhill and uphill.
   The last five fields store the cosine of the maximum slope and the sines of the four slope
   thresholds. The downhill sines are negated. */
struct s_biped_movement_ground
{
	real maximum_slope_angle;                           /* +0x00 */
	real downhill_falloff_angle;                        /* +0x04 */
	real downhill_cutoff_angle;                         /* +0x08 */
	real uphill_falloff_angle;                          /* +0x0c */
	real uphill_cutoff_angle;                           /* +0x10 */
	real downhill_velocity_scale;                       /* +0x14 */
	real uphill_velocity_scale;                         /* +0x18 */
	real cosine_maximum_slope_angle;                    /* +0x1c */
	real negative_sine_downhill_falloff_angle;          /* +0x20 */
	real negative_sine_downhill_cutoff_angle;           /* +0x24 */
	real sine_uphill_falloff_angle;                     /* +0x28 */
	real sine_uphill_cutoff_angle;                      /* +0x2c */
};
CHECK_SIZE(s_biped_movement_ground, 0x30);

/* Flight limits for banking, turning and moving. Linear speeds are in world units per second. */
struct s_biped_movement_flying
{
	real bank_angle;                                    /* +0x00 */
	real bank_apply_time;                               /* +0x04 */
	real bank_decay_time;                               /* +0x08 */
	real pitch_ratio;                                   /* +0x0c */
	real max_velocity;                                  /* +0x10 */
	real max_sidestep_velocity;                         /* +0x14 */
	real acceleration;                                  /* +0x18 */
	real deceleration;                                  /* +0x1c */
	real angular_velocity_maximum;                      /* +0x20 */
	real angular_acceleration_maximum;                  /* +0x24 */
	real crouch_velocity_modifier;                      /* +0x28 */
};
CHECK_SIZE(s_biped_movement_flying, 0x2c);
CHECK_OFFSET(s_biped_movement_flying, max_velocity, 0x10);
CHECK_OFFSET(s_biped_movement_flying, max_sidestep_velocity, 0x14);
CHECK_OFFSET(s_biped_movement_flying, acceleration, 0x18);
CHECK_OFFSET(s_biped_movement_flying, deceleration, 0x1c);
CHECK_OFFSET(s_biped_movement_flying, crouch_velocity_modifier, 0x28);

/* The shape and movement settings of a biped or creature. The biped tag stores them at offset 0x264,
   the creature tag at 0xd4. The bits of flags are 0 centered shape, 1 sphere, 2 walking speeds from
   the player settings, 3 follows surfaces and 4 flies. Bit 5 also moves the object immediately by
   one tick of velocity. */
struct s_biped_movement
{
	dword flags;                                        /* +0x00 */
	real height_standing;                               /* +0x04 */
	real height_crouching;                              /* +0x08 */
	real radius;                                        /* +0x0c */
	real mass;                                          /* +0x10 */
	long living_material_name;                          /* +0x14 */
	long dead_material_name;                            /* +0x18 */
	short living_global_material_index;                 /* +0x1c */
	short dead_global_material_index;                   /* +0x1e */
	s_tag_array dead_sphere_shapes;                     /* +0x20, s_physics_transformed_sphere, 0x80 bytes each */
	s_tag_array pill_shapes;                            /* +0x28, s_physics_capsule_element, 0x50 bytes each */
	s_tag_array sphere_shapes;                          /* +0x30, s_physics_transformed_sphere, 0x80 bytes each */
	s_biped_movement_ground ground_physics;             /* +0x38 */
	s_biped_movement_flying flying_physics;             /* +0x68 */
};
CHECK_SIZE(s_biped_movement, 0x94);
CHECK_OFFSET(s_biped_movement, flags, 0x0);
CHECK_OFFSET(s_biped_movement, radius, 0xc);
CHECK_OFFSET(s_biped_movement, dead_sphere_shapes, 0x20);
CHECK_OFFSET(s_biped_movement, flying_physics, 0x68);

/* The biped fields follow the unit definition. */
struct s_biped_struct_definition
{
	real moving_turning_speed;                          /* 0x1ec, radians per second */
	dword flags;                                        /* 0x1f0, most bits are _biped_definition_*_bit in bipeds.cpp */
	real stationary_turning_threshold;                  /* 0x1f4 */
	real jump_velocity;                                 /* 0x1f8, world units per second */
	real maximum_soft_landing_time;                     /* 0x1fc, seconds */
	real maximum_hard_landing_time;                     /* 0x200, seconds */
	real minimum_soft_landing_velocity;                 /* 0x204, world units per second */
	real minimum_hard_landing_velocity;                 /* 0x208, world units per second */
	real maximum_hard_landing_velocity;                 /* 0x20c, world units per second */
	real death_hard_landing_velocity;                   /* 0x210 */
	real stun_recovery_time;                            /* 0x214, seconds */
	real standing_camera_height;                        /* 0x218 */
	real crouching_camera_height;                       /* 0x21c */
	real crouch_transition_time;                        /* 0x220 */
	real camera_interpolation_start;                    /* 0x224, downward pitch in radians */
	real camera_interpolation_end;                      /* 0x228, full camera offset here, disabled if <= start */
	real camera_forward_movement_scale;                 /* 0x22c */
	real camera_side_movement_scale;                    /* 0x230 */
	real camera_vertical_movement_scale;                /* 0x234 */
	real camera_exclusion_distance;                     /* 0x238 */
	real autoaim_width;                                 /* 0x23c */
	s_biped_definition_lock_on lock_on_data;            /* 0x240 */
	short physics_control_node_index;                   /* 0x248 */
	byte pad_24a[2];
	real cosine_stationary_turning_threshold;           /* 0x24c */
	real crouch_transition_velocity;                    /* 0x250, crouch fraction per second */
	short pelvis_node_index;                            /* 0x254, NONE without a pelvis node */
	short head_node_index;                              /* 0x256, NONE without a head node */
	real headshot_acceleration_scale;                   /* 0x258 */
	s_tag_reference area_damage_effect;                 /* 0x25c */
	s_biped_movement physics;                           /* 0x264 */
	s_tag_array contact_points;                         /* 0x2f8, marker names (longs) */
	s_tag_reference reanimation_character;              /* 0x300 */
	s_tag_reference death_spawn_character;              /* 0x308 */
	word death_spawn_count;                        /* 0x310 */
	byte pad_312[2];
};

/* A complete biped tag, including the object and unit fields shared with vehicles. */
struct s_biped_definition
{
	s_object_definition object;                         /* 0x00 */
	s_unit_struct_definition unit;                      /* 0xbc */
	s_biped_struct_definition biped;                    /* 0x1ec */
};
CHECK_SIZE(s_biped_struct_definition, 0x314 - 0x1ec);
CHECK_OFFSET(s_biped_definition, unit.flags, 0xbc);
CHECK_OFFSET(s_biped_definition, biped.moving_turning_speed, 0x1ec);
CHECK_OFFSET(s_biped_definition, biped.flags, 0x1f0);
CHECK_OFFSET(s_biped_definition, biped.jump_velocity, 0x1f8);
CHECK_OFFSET(s_biped_definition, biped.maximum_soft_landing_time, 0x1fc);
CHECK_OFFSET(s_biped_definition, biped.maximum_hard_landing_time, 0x200);
CHECK_OFFSET(s_biped_definition, biped.minimum_soft_landing_velocity, 0x204);
CHECK_OFFSET(s_biped_definition, biped.minimum_hard_landing_velocity, 0x208);
CHECK_OFFSET(s_biped_definition, biped.maximum_hard_landing_velocity, 0x20c);
CHECK_OFFSET(s_biped_definition, biped.stun_recovery_time, 0x214);
CHECK_OFFSET(s_biped_definition, biped.standing_camera_height, 0x218);
CHECK_OFFSET(s_biped_definition, biped.crouching_camera_height, 0x21c);
CHECK_OFFSET(s_biped_definition, biped.camera_interpolation_start, 0x224);
CHECK_OFFSET(s_biped_definition, biped.camera_interpolation_end, 0x228);
CHECK_OFFSET(s_biped_definition, biped.camera_forward_movement_scale, 0x22c);
CHECK_OFFSET(s_biped_definition, biped.camera_side_movement_scale, 0x230);
CHECK_OFFSET(s_biped_definition, biped.camera_vertical_movement_scale, 0x234);
CHECK_OFFSET(s_biped_definition, biped.camera_exclusion_distance, 0x238);
CHECK_OFFSET(s_biped_definition, biped.autoaim_width, 0x23c);
CHECK_OFFSET(s_biped_definition, biped.cosine_stationary_turning_threshold, 0x24c);
CHECK_OFFSET(s_biped_definition, biped.crouch_transition_velocity, 0x250);
CHECK_OFFSET(s_biped_definition, biped.pelvis_node_index, 0x254);
CHECK_OFFSET(s_biped_definition, biped.head_node_index, 0x256);
CHECK_OFFSET(s_biped_definition, biped.headshot_acceleration_scale, 0x258);
CHECK_OFFSET(s_biped_definition, biped.physics.flags, 0x264);
CHECK_OFFSET(s_biped_definition, biped.physics.height_standing, 0x268);
CHECK_OFFSET(s_biped_definition, biped.physics.height_crouching, 0x26c);
CHECK_OFFSET(s_biped_definition, biped.physics.radius, 0x270);
CHECK_OFFSET(s_biped_definition, biped.physics.mass, 0x274);
CHECK_OFFSET(s_biped_definition, biped.physics.dead_sphere_shapes.address, 0x288);
CHECK_OFFSET(s_biped_definition, biped.physics.pill_shapes.count, 0x28c);
CHECK_OFFSET(s_biped_definition, biped.physics.pill_shapes.address, 0x290);
CHECK_OFFSET(s_biped_definition, biped.physics.sphere_shapes.address, 0x298);
CHECK_OFFSET(s_biped_definition, biped.physics.flying_physics, 0x2cc);
CHECK_OFFSET(s_biped_definition, biped.contact_points.count, 0x2f8);
CHECK_OFFSET(s_biped_definition, biped.contact_points.address, 0x2fc);
CHECK_OFFSET(s_biped_definition, biped.death_spawn_character.tag_index, 0x30c);
CHECK_OFFSET(s_biped_definition, biped.death_spawn_count, 0x310);
CHECK_SIZE(s_biped_definition, 0x314);

/* Creatures have their own steering, attack effects and death delay after the common object fields.
   In flags, bit 1 exposes the creature to area damage that is meant for creatures only. Bit 4 destroys it when it
   hits a live shield. Bit 5 makes it try to attach to the biped it strikes unless the shield kills it. */
struct s_creature_definition
{
	s_object_definition object;
	dword flags;
	short team;
	byte unknownc2[2];
	real max_turn_rate; /* Turn rate in radians per second. Zero with zero acceleration faces the target at once. */
	real acceleration; /* Angular acceleration in radians per second squared. */
	real speed_scale; /* Scales both turn limit and acceleration in scaled speed mode. */
	byte unknownd0[4];
	s_biped_movement physics;
	byte unknown168[4];
	long damage_effect_index; /* The damage effect of a hit, and of the repeated damage while attached. */
	byte unknown170[4];
	long shield_damage_effect_index; /* The damage effect against a live shield. NONE keeps damage_effect_index. */
	/* Lethal damage starts a destruction countdown if either bound is positive.
	   The delay is a random number of seconds between the two bounds. */
	real minimum_death_time;
	real maximum_death_time;
};

CHECK_SIZE(s_creature_definition, 0x180);
CHECK_OFFSET(s_creature_definition, flags, 0xbc);
CHECK_OFFSET(s_creature_definition, team, 0xc0);
CHECK_OFFSET(s_creature_definition, max_turn_rate, 0xc4);
CHECK_OFFSET(s_creature_definition, acceleration, 0xc8);
CHECK_OFFSET(s_creature_definition, speed_scale, 0xcc);
CHECK_OFFSET(s_creature_definition, physics.flags, 0xd4);
CHECK_OFFSET(s_creature_definition, physics.flying_physics, 0x13c);
CHECK_OFFSET(s_creature_definition, damage_effect_index, 0x16c);
CHECK_OFFSET(s_creature_definition, shield_damage_effect_index, 0x174);
CHECK_OFFSET(s_creature_definition, minimum_death_time, 0x178);
CHECK_OFFSET(s_creature_definition, maximum_death_time, 0x17c);

#endif
