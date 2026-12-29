/* The records of a HUD layout tag: the bitmaps, texts and screen effects that the HUD draws, and where they
   stand for each viewport size. Start at s_new_hud_layout_definition, the tag itself, at the end of this file.
   It lists the three kinds of widgets and says when a weapon warns of low ammunition.
   All widgets begin with the fields of s_hud_widget. Conditions choose which ones appear. Each widget selects four
   inputs, numbers such as the shield level or the loaded rounds. They drive the functions that move the widget
   and go to its shader. For shield layers and zones, drawing replaces some of the shader's numbers. */

#ifndef HUD_WIDGETS_H
#define HUD_WIDGETS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* The size of a player's part of the screen. new_hud_get_layout_size picks it for each widget, because on a
   widescreen half view the widgets anchored at the bottom right use the quarter-screen size. */
enum e_hud_layout_size
{
	_hud_layout_full_screen = 0,
	_hud_layout_half_screen,
	_hud_layout_quarter_screen,
	k_hud_layout_size_count
};

/* The points of the screen that widgets are placed from: the corners of the safe area, which is the part that a
   TV shows without clipping, and the HUD center. Any other value follows the primary weapon's stored target
   position while the weapon is locking on or locked. Otherwise, or if projection fails, it lies off screen. */
enum e_hud_anchor
{
	_hud_anchor_top_right = 0,
	_hud_anchor_top_left,
	_hud_anchor_bottom_left,
	_hud_anchor_bottom_right,
	_hud_anchor_center
};

/* The numbers that a widget can select as its four inputs. The weapon inputs, from 48 to 57, are zero without a
   weapon. The clocks with a condition give the game time in seconds while it holds and zero otherwise.
   For the shader, each shield layer replaces inputs 0 and 1 with its displayed and current fill. Each zone
   replaces input 0 with the progress of its capture or, once held, with how much of the hold is left. */
enum e_hud_widget_input
{
	_hud_input_zero = 0,
	_hud_input_one,
	_hud_input_game_seconds,
	_hud_input_opacity,

	_hud_input_shield = 16, /* One for a full shield, more for an overcharged one. */
	_hud_input_body,
	_hud_input_full_primary_aim, /* One at full primary aim strength, zero otherwise. */
	_hud_input_no_selected_grenades, /* One if the selected type has no grenades or no type is selected. */
	_hud_input_first_grenade_count,
	_hud_input_second_grenade_count,
	_hud_input_game_seconds_if_shield_low,
	_hud_input_camouflage_left = 24,
	_hud_input_zero_32 = 32,
	_hud_input_zero_33,

	_hud_input_loaded_rounds = 48,
	_hud_input_heat,
	_hud_input_battery_percent, /* Percent remaining. */
	_hud_input_reserve_rounds,
	_hud_input_barrel_cycle, /* Runs from zero to one over and over while a barrel fires and winds down. */
	_hud_input_is_overheated,
	_hud_input_loaded_fraction,
	_hud_input_game_seconds_if_overheated,
	_hud_input_battery_fraction, /* Fraction remaining. */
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

/* What holds for the player's unit: its grenades, weapons, zoom and equipment. The always flag is set for
   everyone, so it satisfies the required conditions by itself. Exclusions still apply.
   The player's model selects the HUD style.
   The alternate style uses its own colors and sounds and the second image if available, otherwise the first. */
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

/* What the player aims at, from s_hud_player_status::target_flags. A unit that is not hostile counts at any aim
   strength. The next three need full primary aim strength. An object is trackable if a held weapon with a HUD
   layout has a charged shot that can follow it. The two marks come from the lock_on_flags of the model target aimed at.
   Nothing in the game sets the last flag. */
enum e_hud_target_conditions
{
	k_hud_aims_at_not_hostile_flag = 1 << 0,
	k_hud_aims_at_trackable_flag = 1 << 1,
	k_hud_aims_at_first_mark_flag = 1 << 2,
	k_hud_aims_at_second_mark_flag = 1 << 3,
	k_hud_aims_at_unused_flag = 1 << 4
};

/* The state of the weapon that the layout belongs to. The layouts of a unit, a seat or the score have none and
   leave every flag clear. The three below-limit flags use the limits that each widget keeps in s_condition_masks.
   The depleted flag means a battery used up, or an empty magazine and reserve, both with capacity.
   The prompt to change weapons has a test of its own, weapon_status_is_depleted. It accepts a battery used
   fraction of exactly 1 or a first magazine with capacity and no loaded or reserve rounds.
   Reserve capacity does not matter. */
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

/* The kind of game and what the score display shows. The rival is the other player or team in it. The charge is
   that of _hud_input_charge_fraction. The talker is the remote player with the shortest current run of audible
   speech among those heard for 4 through 32766 ticks in a row. */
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

/* s_hud_widget::flags of a bitmap widget. The flips reverse the image. The mirrors add a copy to the right or
   below, and both together add a third copy diagonally opposite. Extend moves the left edge left by ten widths
   and the top edge up by ten heights. It takes the width along x at the top edge and the height along y at the
   right edge. A rotation can shrink either one or turn it negative. Shield layers and zones are flipped but
   neither mirrored nor extended. */
enum e_hud_bitmap_widget_flags
{
	k_hud_bitmap_flip_horizontal_flag = 1 << 0,
	k_hud_bitmap_flip_vertical_flag = 1 << 1,
	k_hud_bitmap_mirror_right_flag = 1 << 2,
	k_hud_bitmap_mirror_below_flag = 1 << 3,
	k_hud_bitmap_extend_flag = 1 << 4
};

/* s_new_hud_bitmap_widget::color_source: what sets the shader's colors. Any other value leaves them alone.
   Players, rivals and zones take their colors from the HUD status. The two appearance sources also give the shader
   the player's four appearance colors if the player index is valid. NONE leaves the stored colors in place.
   A shield is drawn in layers of one full charge each. The
   shield fade gives the primary color of every layer. The HUD style supplies the other two colors for the first
   layer and a fixed palette supplies them for later layers. */
enum e_hud_color_source
{
	_hud_color_player_appearance = 1,
	_hud_color_rival_appearance,
	_hud_color_player,
	_hud_color_rival,
	_hud_color_shield_layers,
	_hud_color_zones = 7 /* Territories: the widget is drawn once for each zone, side by side. */
};

/* s_hud_widget::flags of a text widget. If the number and talker flags are both set, the widget shows the number.
   Without either the text is a message. k_hud_text_two_digits_flag limits a number to 0 through 99 and
   k_hud_text_three_digits_flag to 0 through 999. Both pad it with zeros. If both are set, two digits apply. */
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

/* s_widget_transform::flags: which steps the transform takes. new_hud_widget_layout.cpp defines the record. */
enum e_hud_transform_flags
{
	k_hud_transform_scale_flag = 1 << 0,
	k_hud_transform_rotation_flag = 1 << 1,
	k_hud_transform_offset_flag = 1 << 2
};

struct s_widget_transform;

/* How a widget moves as it is drawn. The first transform, if present, rotates the axes, moves the origin along
   them and scales them. Each step is optional. Its angle, distances or scales come from functions, curves that
   take a named HUD value. Text uses only the resulting origin. Its letters stay upright at their original size. */
struct s_widget_transform_block
{
	long count;
	s_widget_transform *address;
};
CHECK_SIZE(s_widget_transform_block, 0x8);
CHECK_OFFSET(s_widget_transform_block, count, 0x0);
CHECK_OFFSET(s_widget_transform_block, address, 0x4);

/* When the HUD draws a widget: at least one required condition holds and no excluded one does. A missing image,
   text, shader or effect can still leave it out. The three limits set the below-limit flags of
   e_hud_weapon_conditions for the layout's weapon. */
struct s_condition_masks
{
	word required[k_hud_condition_mask_count];
	word excluded[k_hud_condition_mask_count];
	byte battery_used_limit; /* Flag set while the used fraction, from 0 to 1, is below this whole number. */
	byte loaded_round_limit; /* Flag set with fewer rounds in the magazine than this. */
	byte reserve_round_limit; /* Flag set with fewer rounds in reserve than this. */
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
	word flags; /* e_hud_bitmap_widget_flags or e_hud_text_widget_flags. Drawing an overlay reads none. */
};
CHECK_SIZE(s_hud_widget, 0x20);
CHECK_OFFSET(s_hud_widget, input_selectors, 0x4);
CHECK_OFFSET(s_hud_widget, conditions, 0x8);
CHECK_OFFSET(s_hud_widget, anchor, 0x1c);
CHECK_OFFSET(s_hud_widget, flags, 0x1e);

/* A layout image with a sequence, pixel offset and pivot for each size. A sequence is a numbered group of images
   in the bitmap tag. Both bitmap and shader are required. */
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

/* A layout label or number with a font and pixel offset for each size. Nothing is drawn if the shader tag is NONE
   or text is zero. With the number flag, text names the HUD value that new_hud_function_evaluate reads.
   With the talker flag, any other ID shows the name of the player who is talking. The name stays empty without
   a talker or without that player's record. With neither flag, text is the ID of a HUD message. */
struct s_text_widget : s_hud_widget
{
	byte unknown20[0x4];
	long shader_tag_index;
	long text; /* String ID */
	word alignment; /* e_hud_text_alignment */
	byte unknown2e[0x2];
	char fonts[k_hud_layout_size_count]; /* 0 or 1 selects a HUD font (new_hud_font_from_selector). */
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

/* A layout overlay covers the whole view with a screen effect centered on its anchor plus the pixel offset.
   It selects the effect, bitmap sequence and pixel offset by size. An effect of NONE skips it. */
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

/* The HUD layout tag that a weapon, unit, seat or score display names. The byte arrays hold
   s_new_hud_bitmap_widget, s_text_widget and s_new_hud_overlay_widget records.
   Each hand's weapon uses its own layout's ammunition warning thresholds. No other layout warns. Few loaded
   rounds start a warning, or a low battery if the weapon has no magazine. While it lasts, the state of the
   reserve and the battery selects its icon. Holding the trigger can flash the icon between its regular reminders. */
struct s_new_hud_layout_definition
{
	byte unknown00[0x8];
	long bitmap_widget_count;
	byte *bitmap_widgets;
	long text_widget_count;
	byte *text_widgets;
	short low_magazine_threshold; /* Warn at or below this many loaded rounds if the magazine has capacity. */
	/* At or below this many rounds in reserve, the icon warns of a low reserve if the magazine is idle.
	   An empty reserve has an icon of its own even while the magazine is busy. */
	short low_reserve_threshold;
	/* Without magazine capacity, warn at or below this percent remaining. The icons and reminders for the battery
	   depend on a missing reserve capacity instead. */
	real low_battery_percent;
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
