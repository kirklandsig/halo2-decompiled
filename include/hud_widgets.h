/* A HUD layout places bitmaps, text and screen effects for each viewport size.
   Its tag, s_new_hud_layout_definition at the end of this file, lists the three kinds of widgets.
   They share the fields of s_hud_widget. Conditions choose which widgets appear. Each widget selects
   four inputs for its functions and shader. */

#ifndef HUD_WIDGETS_H
#define HUD_WIDGETS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* new_hud_get_layout_size picks a size for each widget. On a widescreen half view, widgets anchored
   at the bottom right use the quarter-screen size. */
enum e_hud_layout_size
{
	_hud_layout_full_screen = 0,
	_hud_layout_half_screen,
	_hud_layout_quarter_screen,
	k_hud_layout_size_count
};

/* The screen points that new_hud_get_anchor_position gives. Other values follow the primary weapon's
   target during lock acquisition or lock, and go off screen if the target cannot be projected. */
enum e_hud_anchor
{
	_hud_anchor_top_right = 0,
	_hud_anchor_top_left,
	_hud_anchor_bottom_left,
	_hud_anchor_bottom_right,
	_hud_anchor_center
};

/* The four numbers that a widget selects for its functions and shader (new_hud_widget_get_inputs). Weapon
   inputs are zero without a weapon. The two conditional clocks give game time in seconds while the
   condition holds and zero otherwise. */
enum e_hud_widget_input
{
	_hud_input_zero = 0,
	_hud_input_one,
	_hud_input_game_seconds,
	_hud_input_opacity,

	_hud_input_shield = 16,
	_hud_input_body,
	_hud_input_aims_at_target, /* One at full primary aim strength, zero otherwise. */
	_hud_input_out_of_grenades, /* Tests only the selected grenade type. */
	_hud_input_first_grenade_count,
	_hud_input_second_grenade_count,
	_hud_input_game_seconds_if_shield_low,
	_hud_input_camouflage_left = 24,
	_hud_input_zero_32 = 32,
	_hud_input_zero_33,

	_hud_input_loaded_rounds = 48,
	_hud_input_heat,
	_hud_input_battery_percent,
	_hud_input_reserve_rounds,
	_hud_input_barrel_cycle,
	_hud_input_is_overheated,
	_hud_input_loaded_fraction,
	_hud_input_game_seconds_if_overheated,
	_hud_input_battery_fraction, /* Fraction remaining, as for battery_percent expressed in percent. */
	_hud_input_target_fraction, /* Lock acquisition progress. Zero again once the target is locked. */

	_hud_input_score_fraction = 64,
	_hud_input_rival_score_fraction,
	_hud_input_shown_lead, /* With scores visible, moves between zero and one (leading) in half a second. */
	_hud_input_charge_fraction, /* Charge of the bomb the player holds in Assault, or capture progress in Territories. */

	k_hud_widget_input_count = 4
};

/* The four masks of s_condition_masks::required and excluded. */
enum e_hud_condition_mask
{
	_hud_conditions_unit = 0,
	_hud_conditions_target,
	_hud_conditions_weapon,
	_hud_conditions_game,
	k_hud_condition_mask_count
};

/* The player's model selects the HUD style. The alternate style uses a second set of images,
   colors and sounds. See new_hud_is_alternate_style. */
enum e_hud_unit_conditions
{
	k_hud_unit_always_flag = 1 << 0,
	k_hud_unit_no_grenade_type_flag = 1 << 1,
	k_hud_unit_first_grenade_type_flag = 1 << 2,
	k_hud_unit_second_grenade_type_flag = 1 << 3,
	k_hud_unit_holds_one_weapon_flag = 1 << 4,
	k_hud_unit_holds_two_weapons_flag = 1 << 5,
	k_hud_unit_not_zoomed_flag = 1 << 6,
	k_hud_unit_first_zoom_step_flag = 1 << 7,
	k_hud_unit_second_zoom_step_flag = 1 << 8,
	k_hud_unit_seat_disallows_weapons_flag = 1 << 9,
	k_hud_unit_zoomed_with_nonzooming_weapon_flag = 1 << 10,
	k_hud_unit_has_motion_sensor_flag = 1 << 11,
	k_hud_unit_has_shields_flag = 1 << 12,
	k_hud_unit_alternate_style_flag = 1 << 13
};

/* These conditions come from the player's target flags. At full primary aim strength, the HUD
   copies the first and second marks from the selected model target's lock_on_flags.
   The target check leaves the unset flag clear. */
enum e_hud_target_conditions
{
	k_hud_aims_at_not_hostile_flag = 1 << 0,
	k_hud_aims_at_trackable_flag = 1 << 1,
	k_hud_aims_at_first_mark_flag = 1 << 2,
	k_hud_aims_at_second_mark_flag = 1 << 3,
	k_hud_aims_at_unset_flag = 1 << 4
};

enum e_hud_weapon_conditions
{
	k_hud_weapon_is_primary_flag = 1 << 0,
	k_hud_weapon_is_secondary_flag = 1 << 1,
	k_hud_weapon_is_stowed_flag = 1 << 2,
	k_hud_weapon_battery_used_below_limit_flag = 1 << 3,
	k_hud_weapon_loaded_below_limit_flag = 1 << 4,
	k_hud_weapon_reserve_below_limit_flag = 1 << 5,
	k_hud_weapon_overheated_flag = 1 << 6,
	k_hud_weapon_depleted_flag = 1 << 7,
	k_hud_weapon_can_lock_on_flag = 1 << 8,
	k_hud_weapon_locking_on_flag = 1 << 9,
	k_hud_weapon_target_locked_flag = 1 << 10
};

enum e_hud_game_conditions
{
	k_hud_game_campaign_flag = 1 << 0,
	k_hud_game_cooperative_flag = 1 << 1,
	k_hud_game_free_for_all_flag = 1 << 2,
	k_hud_game_teams_flag = 1 << 3,
	k_hud_game_leading_flag = 1 << 4,
	k_hud_game_not_leading_flag = 1 << 5,
	k_hud_game_has_timer_flag = 1 << 6,
	k_hud_game_no_timer_flag = 1 << 7,
	k_hud_game_has_rival_flag = 1 << 8,
	k_hud_game_no_rival_flag = 1 << 9,
	k_hud_game_shows_charge_flag = 1 << 10,
	k_hud_game_has_talker_flag = 1 << 11
};

/* s_new_hud_bitmap_widget::flags. Both mirror flags together add a third copy diagonally opposite.
   Extend adds ten image widths to the left and ten heights above. Shield layers and zones skip both effects. */
enum e_hud_bitmap_widget_flags
{
	k_hud_bitmap_flip_horizontal_flag = 1 << 0,
	k_hud_bitmap_flip_vertical_flag = 1 << 1,
	k_hud_bitmap_mirror_right_flag = 1 << 2,
	k_hud_bitmap_mirror_below_flag = 1 << 3,
	k_hud_bitmap_extend_flag = 1 << 4
};

/* s_new_hud_bitmap_widget::color_source selects the colors for the shader.
   Player, rival and zone colors come from the HUD status. The first shield layer uses
   the HUD style's colors. The other layers use a fixed palette. */
enum e_hud_color_source
{
	_hud_color_player_appearance = 1,
	_hud_color_rival_appearance,
	_hud_color_player,
	_hud_color_rival,
	_hud_color_shield_layers,
	_hud_color_zones = 7
};

/* s_text_widget::flags */
enum e_hud_text_widget_flags
{
	k_hud_text_shows_number_flag = 1 << 0,
	k_hud_text_two_digits_flag = 1 << 1,
	k_hud_text_three_digits_flag = 1 << 2,
	k_hud_text_shows_talker_flag = 1 << 3
};

/* s_text_widget::alignment: where the anchor lies on the line of text. */
enum e_hud_text_alignment
{
	_hud_text_starts_at_anchor = 0,
	_hud_text_centered_on_anchor,
	_hud_text_ends_at_anchor
};

/* s_widget_transform::flags */
enum e_hud_transform_flags
{
	k_hud_transform_scale_flag = 1 << 0,
	k_hud_transform_rotation_flag = 1 << 1,
	k_hud_transform_offset_flag = 1 << 2
};

struct s_widget_transform;

/* The widget uses the first transform, if present. It rotates the axes, moves the origin along the
   rotated axes and then scales the axes. */
struct s_widget_transform_block
{
	long count;
	s_widget_transform *address;
};
CHECK_SIZE(s_widget_transform_block, 0x8);
CHECK_OFFSET(s_widget_transform_block, count, 0x0);
CHECK_OFFSET(s_widget_transform_block, address, 0x4);

/* A widget shows if one of the required conditions holds and none of the excluded ones.
   The limits apply to the weapon of the layout and set three bits of its weapon conditions.
   The depleted flag has a separate test. It requires a spent battery or an empty magazine
   and empty reserve that both have capacity. When the HUD decides whether to suggest a weapon
   change, weapon_status_is_depleted also accepts an empty reserve with no capacity. */
struct s_condition_masks
{
	word required[k_hud_condition_mask_count];
	word excluded[k_hud_condition_mask_count];
	byte battery_used_limit; /* Compared directly with the fraction used. All three tests use strict <. */
	byte loaded_round_limit;
	byte reserve_round_limit;
	byte unknown13[0x1];
};
CHECK_SIZE(s_condition_masks, 0x14);
CHECK_OFFSET(s_condition_masks, required, 0x0);
CHECK_OFFSET(s_condition_masks, excluded, 0x8);
CHECK_OFFSET(s_condition_masks, battery_used_limit, 0x10);
CHECK_OFFSET(s_condition_masks, loaded_round_limit, 0x11);
CHECK_OFFSET(s_condition_masks, reserve_round_limit, 0x12);

/* The layout tag gives every widget the same input, visibility and placement fields. */
struct s_hud_widget
{
	byte unknown00[0x4];
	byte input_selectors[k_hud_widget_input_count]; /* e_hud_widget_input */
	s_condition_masks conditions;
	word anchor; /* e_hud_anchor */
	word flags; /* Bitmap and text widgets interpret these bits separately. */
};
CHECK_SIZE(s_hud_widget, 0x20);
CHECK_OFFSET(s_hud_widget, input_selectors, 0x4);
CHECK_OFFSET(s_hud_widget, conditions, 0x8);
CHECK_OFFSET(s_hud_widget, anchor, 0x1c);
CHECK_OFFSET(s_hud_widget, flags, 0x1e);

/* A layout image with a sequence, pixel offset and pivot for each size. Both bitmap and shader are required. */
struct s_new_hud_bitmap_widget : s_hud_widget
{
	byte unknown20[0x4];
	long bitmap_tag;
	byte unknown28[0x4];
	long shader_index;
	char sequences[k_hud_layout_size_count];
	byte unknown33[0x1];
	short full_x;
	short full_y;
	short half_x;
	short half_y;
	short quarter_x;
	short quarter_y;
	/* The point of the image that lies on the anchor, as parts of its width and height. The pixel offset
	   above and then the transform move it from there. */
	point2f full_pivot;
	point2f half_pivot;
	point2f quarter_pivot;
	s_widget_transform_block transform;
	word color_source; /* e_hud_color_source */
	byte unknown62[0x2];
};
CHECK_SIZE(s_new_hud_bitmap_widget, 0x64);
CHECK_OFFSET(s_new_hud_bitmap_widget, bitmap_tag, 0x24);
CHECK_OFFSET(s_new_hud_bitmap_widget, shader_index, 0x2c);
CHECK_OFFSET(s_new_hud_bitmap_widget, sequences, 0x30);
CHECK_OFFSET(s_new_hud_bitmap_widget, full_x, 0x34);
CHECK_OFFSET(s_new_hud_bitmap_widget, half_x, 0x38);
CHECK_OFFSET(s_new_hud_bitmap_widget, quarter_x, 0x3c);
CHECK_OFFSET(s_new_hud_bitmap_widget, full_pivot, 0x40);
CHECK_OFFSET(s_new_hud_bitmap_widget, half_pivot, 0x48);
CHECK_OFFSET(s_new_hud_bitmap_widget, quarter_pivot, 0x50);
CHECK_OFFSET(s_new_hud_bitmap_widget, transform, 0x58);
CHECK_OFFSET(s_new_hud_bitmap_widget, color_source, 0x60);

/* A layout label or number with a font and pixel offset for each size. A shader tag of NONE skips the draw. */
struct s_text_widget : s_hud_widget
{
	byte unknown20[0x4];
	long shader_tag_index;
	long text; /* Zero skips the widget. A label uses a message ID. A number uses a string ID
	              that names the value to read with new_hud_function_evaluate.
	              A widget that shows the talker's name needs only a nonzero value. */
	word alignment; /* e_hud_text_alignment */
	byte unknown2e[0x2];
	char fonts[k_hud_layout_size_count];
	byte unknown33[0xd];
	short full_x;
	short full_y;
	short half_x;
	short half_y;
	short quarter_x;
	short quarter_y;
	s_widget_transform_block transform;
};
CHECK_SIZE(s_text_widget, 0x54);
CHECK_OFFSET(s_text_widget, shader_tag_index, 0x24);
CHECK_OFFSET(s_text_widget, text, 0x28);
CHECK_OFFSET(s_text_widget, alignment, 0x2c);
CHECK_OFFSET(s_text_widget, fonts, 0x30);
CHECK_OFFSET(s_text_widget, full_x, 0x40);
CHECK_OFFSET(s_text_widget, half_x, 0x44);
CHECK_OFFSET(s_text_widget, quarter_x, 0x48);
CHECK_OFFSET(s_text_widget, transform, 0x4c);

/* A layout overlay selects an effect, bitmap sequence and pixel offset by size. An effect of NONE skips it. */
struct s_new_hud_overlay_widget : s_hud_widget
{
	byte unknown20[0x4];
	long bitmap_tag_index;
	byte unknown28[0x4];
	long full_screen_effect_index;
	byte unknown30[0x4];
	long half_screen_effect_index;
	byte unknown38[0x4];
	long quarter_screen_effect_index;
	char sequences[k_hud_layout_size_count];
	byte unknown43;
	short full_x;
	short full_y;
	short half_x;
	short half_y;
	short quarter_x;
	short quarter_y;
};
CHECK_SIZE(s_new_hud_overlay_widget, 0x50);
CHECK_OFFSET(s_new_hud_overlay_widget, bitmap_tag_index, 0x24);
CHECK_OFFSET(s_new_hud_overlay_widget, full_screen_effect_index, 0x2c);
CHECK_OFFSET(s_new_hud_overlay_widget, half_screen_effect_index, 0x34);
CHECK_OFFSET(s_new_hud_overlay_widget, quarter_screen_effect_index, 0x3c);
CHECK_OFFSET(s_new_hud_overlay_widget, sequences, 0x40);
CHECK_OFFSET(s_new_hud_overlay_widget, full_x, 0x44);

/* The tag of a HUD layout. A weapon, a unit, a seat and the score display each name one. The thresholds
   say when a weapon with this layout warns of low ammunition. The code steps through the widgets by bytes:
   s_new_hud_bitmap_widget, s_text_widget and s_new_hud_overlay_widget. */
struct s_new_hud_layout_definition
{
	byte unknown00[0x8];
	long bitmap_widget_count;
	byte *bitmap_widgets;
	long text_widget_count;
	byte *text_widgets;
	short low_magazine_threshold; /* Warn at or below these counts in rounds. */
	short low_reserve_threshold;
	real low_battery_percent; /* Warn at or below this percentage remaining. */
	long overlay_widget_count;
	byte *overlay_widgets;
};
CHECK_OFFSET(s_new_hud_layout_definition, bitmap_widget_count, 0x8);
CHECK_OFFSET(s_new_hud_layout_definition, text_widget_count, 0x10);
CHECK_OFFSET(s_new_hud_layout_definition, low_magazine_threshold, 0x18);
CHECK_OFFSET(s_new_hud_layout_definition, low_reserve_threshold, 0x1a);
CHECK_OFFSET(s_new_hud_layout_definition, low_battery_percent, 0x1c);
CHECK_OFFSET(s_new_hud_layout_definition, overlay_widget_count, 0x20);
CHECK_OFFSET(s_new_hud_layout_definition, overlay_widgets, 0x24);

#endif
