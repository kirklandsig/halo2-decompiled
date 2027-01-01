/* An object's model ties its visible parts to collision, physics, animation and damage.
   The tag itself is s_model_tag_view, at the end, and the records before it are its lists. Three of them have
   regions. Those of the model (s_model_region_mapping) are its named parts, each with the permutations that can
   replace it. A variant narrows that choice for each region. It decides which parts appear together, which objects
   to attach and which voice to use. The regions of s_damage_info take damage of their own, and the stages of their
   destruction can change the parts. */

#ifndef MODEL_TAG_H
#define MODEL_TAG_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "object_drawing_state.h"
#include "impacts.h"

enum { k_model_deferred_mask_words = 8 };

struct s_model_variant_permutation;

/* A node in the model skeleton. Its name identifies it across models. */
struct s_model_node_name_view
{
	long name;
	short parent_node_index;  /* NONE at the root */
	byte unknown06[0x5c - 6];
};
CHECK_SIZE(s_model_node_name_view, 0x5c);
CHECK_OFFSET(s_model_node_name_view, name, 0x0);
CHECK_OFFSET(s_model_node_name_view, parent_node_index, 0x4);

/* Lists the permutations a variant allows for one region and sets the drawing order of its transparent parts.
   Each entry names a permutation by its index in the model region and supplies a weight and alternatives.
   See s_model_variant_permutation in render_model_nodes_and_permutations.cpp. */
struct s_variant_region_choices
{
	byte unknown00[8];
	long permutation_count;
	s_model_variant_permutation *permutations;
	short transparent_sort_level;  /* 0 to 15 */
	byte unknown12[2];
};
CHECK_SIZE(s_variant_region_choices, 0x14);
CHECK_OFFSET(s_variant_region_choices, permutation_count, 0x8);
CHECK_OFFSET(s_variant_region_choices, permutations, 0xc);
CHECK_OFFSET(s_variant_region_choices, transparent_sort_level, 0x10);

/* The variant attaches the child at the parent marker. A child marker name of zero or NONE uses
   the child's origin. A child tag index of NONE skips the attachment. */
struct s_model_variant_child
{
	long parent_marker_name;
	long child_marker_name;
	byte unknown08[4];
	long child_tag_index;
};
CHECK_SIZE(s_model_variant_child, 0x10);
CHECK_OFFSET(s_model_variant_child, parent_marker_name, 0x0);
CHECK_OFFSET(s_model_variant_child, child_marker_name, 4);
CHECK_OFFSET(s_model_variant_child, child_tag_index, 0xc);

/* Each model region indexes the variant's regions here. NONE leaves the choice of permutation
   to the model and gives the region a transparent sort level of zero. */
struct s_model_variant
{
	long name;
	char region_indices[k_model_region_limit];
	byte unknown14[4];
	s_variant_region_choices *regions;
	long child_count;
	s_model_variant_child *children;
	byte unknown24[0x2c - 0x24];
	/* Names the playback settings for spoken lines. Zero or NONE keeps the label already chosen for the unit. */
	long playback_label;
	byte unknown30[4];
	long dialogue_tag_index;
};
CHECK_SIZE(s_model_variant, 0x38);
CHECK_OFFSET(s_model_variant, name, 0x0);
CHECK_OFFSET(s_model_variant, region_indices, 0x4);
CHECK_OFFSET(s_model_variant, regions, 0x18);
CHECK_OFFSET(s_model_variant, child_count, 0x1c);
CHECK_OFFSET(s_model_variant, children, 0x20);
CHECK_OFFSET(s_model_variant, playback_label, 0x2c);
CHECK_OFFSET(s_model_variant, dialogue_tag_index, 0x34);

struct s_damage_node;
struct s_damage_seat;
struct s_damage_constraint;

/* One possible stage in the destruction of a damage region (0x50 bytes). vitality_threshold is a share of the
   region's vitality, which is 1 while the region is untouched. When damage brings it down to the threshold, the game
   tests the other conditions of the stage, which can put the stage off or skip it for good. A stage that takes
   place puts the model's part affected_part_index into damage_state, unless one of the two is NONE. A positive
   delay, in seconds, lets effect_index play first and the stage follow. */
struct s_damage_info_stage
{
	short unknown00;
	word constraint_action;  /* Break or loosen the joints of constraint_name, all or one (_constraint_ in damage.cpp). */
	dword flags;  /* The conditions and results of the stage (k_damage_stage_ in damage.cpp). */
	real vitality_threshold;
	byte unknown0c[4];
	long destruction_effect_index;
	byte unknown14[4];
	long area_damage_index;  /* damage that the stage does to everything around damage_marker_name, or NONE */
	byte unknown1c[4];
	short damage_state;
	short affected_part_index;
	long effect_marker_name;  /* where the destruction effect plays */
	long damage_marker_name;
	real delay;
	byte unknown30[4];
	long effect_index;
	long delay_effect_marker;  /* where effect_index plays */
	long constraint_name;  /* a single joint or a group of joints */
	long seat_name;  /* whoever sits there must get out at once */
	real skip_chance;  /* 0 to 1 */
	/* Destroys the variant children of every kind that some variant attaches at this marker, wherever they sit.
	   Zero or NONE destroys none. */
	long child_attachment_marker;
	/* An ordinary hit must do more than this share of the region's vitality. With k_damage_stage_at_most_threshold
	   it must do no more. damage_destroy_region tests a value of 1 and accepts equality either way. */
	real damage_threshold;
};
CHECK_SIZE(s_damage_info_stage, 0x50);
CHECK_OFFSET(s_damage_info_stage, effect_index, 0x34);
CHECK_OFFSET(s_damage_info_stage, constraint_name, 0x3c);

/* A place on the object that takes damage of its own. Vitality is a fraction of the body's maximum.
   The damage level measures how much of the damage needed for the next stage has accumulated.
   It starts to fall after damage_level_delay seconds. */
struct s_damage_info_region
{
	long name;
	dword flags;  /* how hits, death and repair affect the region (k_damage_region_ in damage.cpp) */
	real vitality;
	long stage_count;  /* an object keeps one bit per stage, s_object_region_state::spent_stages in damage.h */
	s_damage_info_stage *stages;
	byte unknown14[0x24 - 0x14];
	real damage_level_delay;
	byte unknown28[4];
	real damage_level_decay_rate;  /* share of a full level per second, or zero to keep the damage */
	byte unknown30[4];
	short restored_part_index;  /* the model's part that goes back to its first state on repair, or NONE */
	byte unknown36[2];
};
CHECK_SIZE(s_damage_info_region, 0x38);
CHECK_OFFSET(s_damage_info_region, stages, 0x10);
CHECK_OFFSET(s_damage_info_region, damage_level_decay_rate, 0x2c);

/* How much damage an object takes and how its body and shield recover. Damage and shield effects use the first damage
   block in the model. It governs the object and which hits it takes for its children. The object keeps what is left of
   body and shield as fractions of the two maximums. A strong hit stuns body or shield, which means that it does not
   recharge for that many seconds. A character's own settings can replace the times, rates and limits of a unit. */
struct s_damage_info
{
	union
	{
		dword flags;  /* how hits pass to and from children, and what is protected (k_damage_info_ in damage.cpp) */
		byte flags_low;
	};
	byte unknown04[4];
	short default_region_index;  /* takes the hits on no particular material */
	byte unknown0a[7];
	byte damage_source;  /* the kind of damage that a stage's area damage is reported as */
	byte unknown12[0x28 - 0x12];
	real maximum_body_vitality;
	real body_stun_damage_threshold;  /* Damage above this stuns the body. */
	real body_stun_time;
	byte unknown34[4];
	real body_recharge_limit;  /* the fraction up to which the body recovers by itself */
	byte unknown3c[0x80 - 0x3c];
	long first_person_shield_hit_material;
	byte unknown84[4];
	long shield_hit_material;
	real maximum_shield_vitality;
	byte unknown90[4];
	real shield_stun_damage_threshold;  /* Damage above this stuns the shield. */
	real shield_stun_time;
	byte unknown9c[4];
	real shield_damaged_threshold;  /* the fraction below which shield_damaged_effect plays, once until a recharge carries the shield past its limit */
	byte unknowna4[4];
	long shield_damaged_effect;
	byte unknownac[4];
	long shield_depleted_effect;
	byte unknownb4[4];
	long shield_recharge_effect;  /* plays when the shield starts to recover */
	long region_count;
	s_damage_info_region *regions;
	long node_reaction_count;
	s_damage_node *node_reactions;  /* Each s_damage_node in damage.cpp selects a reaction animation for a hit on that node. */
	c_surface_material_index shield_material_index;  /* what a hit strikes while the shield holds */
	short default_material_index;  /* what a hit strikes on no particular material */
	real shield_recharge_rate;  /* fraction per second, as the next */
	real body_recharge_rate;
	long seat_count;
	s_damage_seat *seats;
	union
	{
		long joint_count;
		/* Simulation sends this byte as a five-bit count. Each of up to 16 joints
		   gets one bit in the broken mask and one in the loosened mask. */
		byte joint_count_byte;
	};
	s_damage_constraint *constraints;
	byte unknowne8[4];
	long first_person_overcharge_material;
	byte unknownf0[4];
	long overcharge_material;
};
CHECK_SIZE(s_damage_info, 0xf8);
CHECK_OFFSET(s_damage_info, maximum_body_vitality, 0x28);
CHECK_OFFSET(s_damage_info, body_recharge_limit, 0x38);
CHECK_OFFSET(s_damage_info, first_person_shield_hit_material, 0x80);
CHECK_OFFSET(s_damage_info, shield_hit_material, 0x88);
CHECK_OFFSET(s_damage_info, maximum_shield_vitality, 0x8c);
CHECK_OFFSET(s_damage_info, shield_depleted_effect, 0xb0);
CHECK_OFFSET(s_damage_info, shield_recharge_effect, 0xb8);
CHECK_OFFSET(s_damage_info, region_count, 0xbc);
CHECK_OFFSET(s_damage_info, regions, 0xc0);
CHECK_OFFSET(s_damage_info, node_reaction_count, 0xc4);
CHECK_OFFSET(s_damage_info, node_reactions, 0xc8);
CHECK_OFFSET(s_damage_info, shield_material_index, 0xcc);
CHECK_OFFSET(s_damage_info, default_material_index, 0xce);
CHECK_OFFSET(s_damage_info, shield_recharge_rate, 0xd0);
CHECK_OFFSET(s_damage_info, body_recharge_rate, 0xd4);
CHECK_OFFSET(s_damage_info, seat_count, 0xd8);
CHECK_OFFSET(s_damage_info, seats, 0xdc);
CHECK_OFFSET(s_damage_info, joint_count, 0xe0);
CHECK_OFFSET(s_damage_info, joint_count_byte, 0xe0);
CHECK_OFFSET(s_damage_info, constraints, 0xe4);
CHECK_OFFSET(s_damage_info, first_person_overcharge_material, 0xec);
CHECK_OFFSET(s_damage_info, overcharge_material, 0xf4);

/* A surface in the model selects a material and the region that takes a hit. */
struct s_model_surface_material
{
	byte unknown00[6];
	short damage_region_index;  /* NONE for no region */
	byte unknown08[8];
	short material_index;
	byte unknown12[2];
};
CHECK_SIZE(s_model_surface_material, 0x14);
CHECK_OFFSET(s_model_surface_material, damage_region_index, 0x6);
CHECK_OFFSET(s_model_surface_material, material_index, 0x10);

/* The bits of s_model_target::lock_on_flags. */
enum
{
	k_model_target_allows_lock_flag = 1 << 0,           /* weapons can lock on to the target */
	k_model_target_tracks_with_shield_flag = 1 << 1,    /* charged shots follow it while it has a shield */
	/* At full primary aim strength, these set the first and second target mark conditions for HUD widgets. */
	k_model_target_first_hud_mark_flag = 1 << 2,
	k_model_target_second_hud_mark_flag = 1 << 3,
	k_model_target_tracks_always_flag = 1 << 4          /* charged shots follow it with or without a shield */
};

/* A marker that actors and the player's aim assist can aim at. Weapons and the HUD use its lock-on flags. */
struct s_model_target
{
	long marker_name;
	real radius;  /* world units */
	/* The target counts only within this angle of the marker's forward axis, in radians. For the aim assist zero means
	   from every side. */
	real maximum_facing_angle;
	short damage_region_index;  /* NONE for no region */
	byte unknown0e[2];
	real turn_score_scale;  /* how strongly the target helps a player's view to turn, zero for no aim assist at all */
	dword lock_on_flags;
	/* Range in world units for aim assist while a weapon tracks a target. Zero uses the weapon's own range.
	   Beyond this range, active lock-on tracking rejects the target and homing ranks it lower.
	   An idle lock-on trigger skips the lock-on range test. */
	real tracking_range;
};
CHECK_SIZE(s_model_target, 0x1c);
CHECK_OFFSET(s_model_target, marker_name, 0x0);
CHECK_OFFSET(s_model_target, radius, 0x4);
CHECK_OFFSET(s_model_target, maximum_facing_angle, 0x8);
CHECK_OFFSET(s_model_target, damage_region_index, 0xc);
CHECK_OFFSET(s_model_target, turn_score_scale, 0x10);
CHECK_OFFSET(s_model_target, lock_on_flags, 0x14);
CHECK_OFFSET(s_model_target, tracking_range, 0x18);

/* One choice for a region, with its counterparts in the collision and physics models. */
struct s_model_permutation_mapping
{
	long name;
	/* Bit 0, k_permutation_is_not_random_flag, excludes this choice from the random draw when the variant supplies
	   no choices. If all are excluded, the first permutation is still the fallback. */
	byte flags;
	signed char collision_index;
	signed char physics_index;
	byte unknown07;
};
CHECK_SIZE(s_model_permutation_mapping, 0x8);
CHECK_OFFSET(s_model_permutation_mapping, flags, 4);
CHECK_OFFSET(s_model_permutation_mapping, collision_index, 0x5);
CHECK_OFFSET(s_model_permutation_mapping, physics_index, 0x6);

/* A named part of the model and the permutations that can replace it. */
struct s_model_region_mapping
{
	long name;
	signed char collision_index;
	signed char physics_index;
	byte unknown06[2];
	long permutation_count;
	s_model_permutation_mapping *permutations;
};
CHECK_SIZE(s_model_region_mapping, 0x10);
CHECK_OFFSET(s_model_region_mapping, collision_index, 0x4);
CHECK_OFFSET(s_model_region_mapping, physics_index, 0x5);
CHECK_OFFSET(s_model_region_mapping, permutation_count, 0x8);
CHECK_OFFSET(s_model_region_mapping, permutations, 0xc);

/* The distances from the camera, in world units, that set the detail of an object and fade the object and its
   shadow. If end_distance is positive, the object fades from start_distance to end_distance, and object cleanup
   reads end_distance too. The shadow fades by itself, from detail_distances[4 - shadow_level] on. A shadow level
   of 4 or more keeps the shadow at any distance. object_choose_detail_level takes detail_distances[i] as the near
   boundary of level i. */
struct s_model_distance_settings
{
	real end_distance, start_distance;
	byte unknown08[4];
	real detail_distances[6];
	word shadow_level;
};
CHECK_OFFSET(s_model_distance_settings, shadow_level, 0x24);

/* The model tag referenced by an object definition. Optional tag indices can be NONE. */
struct s_model_tag_view
{
	byte unknown00[4];
	long render_model_index;
	byte unknown08[4];
	long collision_model_index;
	byte unknown10[4];
	long animation_graph_index;
	byte unknown18[0x24 - 0x18];
	long physics_model_index;
	s_model_distance_settings distance_settings;
	long variant_count;
	s_model_variant *variants;
	byte unknown58[4];
	s_model_surface_material *materials;
	long damage_info_count;
	s_damage_info *damage_info;
	long target_count;
	s_model_target *targets;
	long region_count;
	s_model_region_mapping *region_mappings;
	long node_count;
	s_model_node_name_view *nodes;
	byte unknown80[0x90 - 0x80];
	long dialogue_tag_index;
	byte unknown94[0x9c - 0x94];
	/* Bit 0 keeps the object camouflaged. Bits 1 and 2 choose empty or unbounded camouflage bounds.
	   First-person models always use unbounded bounds for camouflage. The names are in object_render_setup.cpp. */
	dword camouflage_flags;
	long playback_label;  /* playback settings for spoken lines, unless a variant names its own */
	/* Two bit masks. An object that stores its orientations can defer animation sampling for the nodes of
	   the first mask. Drawing a section of the second mask calls for that sample.
	   See object_nodes_complete_for_rendering. */
	dword deferred_node_mask[k_model_deferred_mask_words];
	dword deferred_section_mask[k_model_deferred_mask_words];
	byte unknowne4[0xf4 - 0xe4];
	long function_overlay_material;  /* drawn over the object while the function below is above zero, or NONE */
	long overlay_function_name;  /* the object's function that gives the overlay its strength */
};
CHECK_SIZE(s_model_tag_view, 0xfc);
CHECK_OFFSET(s_model_tag_view, render_model_index, 0x4);
CHECK_OFFSET(s_model_tag_view, collision_model_index, 0xc);
CHECK_OFFSET(s_model_tag_view, animation_graph_index, 0x14);
CHECK_OFFSET(s_model_tag_view, physics_model_index, 0x24);
CHECK_OFFSET(s_model_tag_view, distance_settings, 0x28);
CHECK_OFFSET(s_model_tag_view, distance_settings.detail_distances, 0x34);
CHECK_OFFSET(s_model_tag_view, distance_settings.shadow_level, 0x4c);
CHECK_OFFSET(s_model_tag_view, variant_count, 0x50);
CHECK_OFFSET(s_model_tag_view, variants, 0x54);
CHECK_OFFSET(s_model_tag_view, materials, 0x5c);
CHECK_OFFSET(s_model_tag_view, damage_info_count, 0x60);
CHECK_OFFSET(s_model_tag_view, damage_info, 0x64);
CHECK_OFFSET(s_model_tag_view, target_count, 0x68);
CHECK_OFFSET(s_model_tag_view, targets, 0x6c);
CHECK_OFFSET(s_model_tag_view, region_count, 0x70);
CHECK_OFFSET(s_model_tag_view, region_mappings, 0x74);
CHECK_OFFSET(s_model_tag_view, node_count, 0x78);
CHECK_OFFSET(s_model_tag_view, nodes, 0x7c);
CHECK_OFFSET(s_model_tag_view, dialogue_tag_index, 0x90);
CHECK_OFFSET(s_model_tag_view, camouflage_flags, 0x9c);
CHECK_OFFSET(s_model_tag_view, playback_label, 0xa0);
CHECK_OFFSET(s_model_tag_view, deferred_node_mask, 0xa4);
CHECK_OFFSET(s_model_tag_view, deferred_section_mask, 0xc4);
CHECK_OFFSET(s_model_tag_view, function_overlay_material, 0xf4);
CHECK_OFFSET(s_model_tag_view, overlay_function_name, 0xf8);

#endif
