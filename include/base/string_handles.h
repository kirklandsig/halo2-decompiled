/* String handles name animations, markers, shader and HUD inputs, and menu labels.
   The high byte holds the length of the string, the other three bytes its number in the string table.
   Zero means no string.
   The list starts with effect markers and shader inputs. Animation names begin at
   _string_id_current. Look for _marker_unit_body for other markers, _hud_function_alternate_style
   for HUD inputs and _saved_game_label_default_profile for menu labels. */

#ifndef STRING_HANDLES_H
#define STRING_HANDLES_H

enum string_handle
{
	_string_id_none = 0,

	/* Directions supplied at an impact. Attached particle systems also use up and down. */
	_marker_effect_normal = 0x60000b8,  /* away from the surface */
	_marker_effect_direction = 0x700054c,
	_marker_effect_reverse = 0x8000550,
	_marker_effect_reflection = 0xa0000bf,
	_marker_effect_down = 0x70000c0,
	_marker_effect_up = 0x20000ca,

	/* Special marker names in effect_create_locations. */
	_marker_effect_node_zero_fallback = 0x400054f,  /* Uses node zero if the object has no such marker. */
	_marker_effect_given_at_start = 0x700054e,  /* Use s_effect_parameters.marker_name. */

	/* Particle systems supply all three inputs. Beams supply only age, the progress of the effect event. */
	_shader_input_system_age = 0x3000577,  /* 0 to 1 */
	_shader_input_system_random_0 = 0xd00069e,
	_shader_input_system_random_1 = 0xd00069f,

	/* Names that stand for another one in an animation request. Current uses the stored name or its default
	   if missing. Default takes the usual name of its kind (s_animation_state::names_resolve). The graph can
	   override the weapon class unless it is dual. Any is the entry of the animation graph that a lookup
	   falls back to. */
	_string_id_current = 0x7000101,
	_string_id_default = 0x7000001,
	_string_id_any = 0x30000d9,

	/* Unit stances, the menu preview, weapon classes and turns in place. */
	_animation_mode_default = 0x6000086,
	_animation_mode_after_script = 0x6000085,
	_animation_mode_crouched = 0x6000087,
	_animation_mode_retreat = 0x4000089,
	_animation_mode_impulse_reaction = 0x70000c9,
	_unit_mode_skip_idle_turn = 0x7000039,
	_unit_mode_ignores_facing = 0x6000084,  /* The biped skips the ordinary turn toward its facing goal. */
	_animation_mode_menu_preview = 0x20001b3,
	_animation_default_weapon_class = 0x7000083,
	_animation_dual_weapon_class = 0x400054b,
	_animation_turn_left = 0x900000e,
	_animation_turn_right = 0xa00000f,

	/* Unit and vehicle function. */
	_unit_function_boost = 0x5000581,

	/* Dialogue gestures in g_vocalization_animation_table. The number is the table slot.
	   For a directed gesture the speaker turns toward the target first. Without a target it plays
	   at once, as an immediate gesture does. */
	_animation_gesture_directed_1 = 0x900077e,
	_animation_gesture_immediate_2 = 0x5000768,
	_animation_gesture_directed_5 = 0x5000769,
	_animation_gesture_directed_6 = 0x500076a,
	_animation_gesture_directed_7 = 0x500076b,
	_animation_gesture_immediate_8 = 0x400076c,
	_animation_gesture_directed_9 = 0x400076d,
	_animation_gesture_directed_10 = 0x700076e,
	_animation_gesture_immediate_11 = 0x800076f,

	/* Idle, surprise and movement animations. */
	_animation_idle = 0x400000c,
	_animation_random_idle = 0x600005f,
	_animation_surprise_front = 0xe00002a,
	_animation_surprise_rear = 0xd00002b,
	_animation_move_forward = 0xa000014,
	_animation_move_back = 0x9000015,
	_animation_move_left = 0x9000016,
	_animation_move_right = 0xa000017,
	_animation_dive_forward = 0xa000010,
	_animation_dive_back = 0x9000011,
	_animation_dive_left = 0x9000012,
	_animation_dive_right = 0xa000013,
	_animation_evade_left = 0xa00002d,
	_animation_evade_right = 0xb00002e,
	/* The animation state blends each direction with its slower counterpart. */
	_animation_move_forward_slow = 0xa000521,
	_animation_move_back_slow = 0x9000522,
	_animation_move_left_slow = 0x9000523,
	_animation_move_right_slow = 0xa000524,
	_animation_prepare_jump = 0xa00003e,
	_animation_rising = 0xd00003f,
	_animation_airborne = 0x800001e,
	_animation_landing_0 = 0x900001f,  /* soft landing */
	_animation_landing_1 = 0x9000020,  /* hard landing */
	_animation_landing_attack = 0x90006b2,
	_animation_mode_flying = 0x6000542,
	_animation_takeoff = 0x7000543,
	_animation_land = 0x400069d,
	_animation_mode_vertical = 0x50000cb,
	_animation_enter_vertical = 0x60000cc,
	_animation_exit_vertical = 0x60000cd,
	_animation_vault = 0x5000281,
	_animation_climb = 0x5000534,
	_animation_smash_ahead_or_left = 0xa00022d,
	_animation_smash_right = 0xb00022e,

	/* Seat entries in g_unit_seat_entry_animation_table and poses in unit_actions.cpp. */
	_animation_enter = 0x5000049,
	_animation_seat_entry_1 = 0x7000679,
	_animation_seat_entry_2 = 0x700067a,
	_animation_seat_entry_3 = 0x700067b,
	_animation_seat_entry_4 = 0x700067c,
	_animation_exit = 0x400004a,
	_animation_board = 0x50000c3,
	_animation_eject = 0x80000c4,
	_animation_open = 0x700005c,
	_animation_close = 0x700005d,
	_animation_squad_spawn = 0x800061e,
	/* Cover and peek use the same pose numbers. 1 is right, 2 is left and 3 is center. */
	_animation_cover_1 = 0x110001b4,
	_animation_cover_2 = 0x120001b5,
	_animation_cover_3 = 0xc0006c3,
	_animation_peek_1 = 0x10000229,
	_animation_peek_2 = 0x1100022a,
	_animation_peek_3 = 0xb0006c4,
	_animation_perch_0 = 0xf000545,
	_animation_perch_1 = 0x10000546,
	_animation_perch_2 = 0x11000555,
	_animation_perch_3 = 0x12000547,

	/* Damage and revival in unit_object_type.cpp and unit_actions.cpp. */
	_animation_flinch = 0x700002c,
	_animation_soft_flinch = 0x600008b,
	_animation_hard_flinch = 0x600008c,
	_animation_scripted = 0xe0000c2,  /* the name under which a given animation plays (s_animation_state::play) */
	/* Default overlay and the three choices in acceleration_overlay_get. */
	_animation_overlay_default = 0x400004c,
	_animation_overlay_forward_acceleration = 0xe000044,
	_animation_overlay_sideways_acceleration = 0xe000045,
	_animation_overlay_vertical_acceleration = 0xb000046,
	_animation_death_airborne = 0xd000042,
	_animation_death_grounded = 0xc000043,
	_animation_revival_hold_0 = 0xc0005b7,
	_animation_revival_hold_1 = 0xb0005b8,
	_animation_revival_release = 0xf00003a,
	_animation_revival_end_alternate = 0xe00003b,

	/* Weapon and grenade actions in unit_action_play_weapon_animation and first_person_weapon_state_animation.
	   The suffix 0 or 1 selects a barrel for firing or a failed shot, a magazine for reloading or
	   chambering, and a trigger for charging. The same numbering applies to the offhand weapon. */
	_animation_draw = 0x5000024,
	_animation_draw_alternate = 0x1000006e,
	_animation_put_away = 0x8000025,
	_animation_fire_0 = 0x6000006,
	_animation_fire_1 = 0x6000007,
	_animation_reload_0 = 0x8000002,
	_animation_reload_1 = 0x8000003,
	_animation_chamber_0 = 0x9000004,
	_animation_chamber_1 = 0x9000005,
	_animation_charge_0 = 0x9000008,
	_animation_charge_1 = 0x9000009,
	_animation_overheat = 0xb00006d,
	_animation_overheated = 0xa000066,
	_animation_recover = 0x8000071,
	_animation_offhand_draw = 0xa000537,
	_animation_offhand_draw_alternate = 0x15000538,
	_animation_offhand_put_away = 0xd000539,
	_animation_offhand_fire_0 = 0xb00053e,
	_animation_offhand_fire_1 = 0xb00053f,
	_animation_offhand_reload_0 = 0xd00053a,
	_animation_offhand_reload_1 = 0xd00053b,
	_animation_offhand_chamber_0 = 0xe00053c,
	_animation_offhand_chamber_1 = 0xe00053d,
	_animation_offhand_charge_0 = 0xe000540,
	_animation_offhand_charge_1 = 0xe000541,
	_animation_offhand_overheat = 0x1000067e,
	_animation_offhand_overheated = 0xf00067f,
	_animation_offhand_recover = 0xd000680,
	_animation_failed_shot_0 = 0x900006a,
	_animation_failed_shot_1 = 0x900006b,
	_animation_first_person_reload_empty = 0xc000064,
	_animation_first_person_reload_partial = 0xb000065,
	_animation_first_person_reload_first_stage = 0xc0005ae,
	_animation_first_person_reload_later_stage_empty = 0x150005af,
	_animation_first_person_reload_later_stage_partial = 0x140005b0,
	_animation_first_person_reload_end = 0xb0005b1,
	_animation_first_person_charge = 0xb000067,
	_animation_plant_weapon = 0x60006ac,
	_animation_throw_grenade = 0xd000021,
	_animation_throw_grenade_alternate = 0x1000006c,

	/* Melee variants, successive strikes and random choices in unit_actions.cpp. */
	_animation_melee = 0x500000a,
	_animation_melee_variant_1 = 0xa0005b9,
	_animation_melee_variant_2 = 0xe00067d,
	_animation_melee_variant_3 = 0xc0006cd,
	_animation_melee_rising = 0xa000040,
	_animation_melee_airborne = 0xe000038,
	_animation_melee_flurry = 0xc0006b3,
	_animation_melee_first = 0xc000073,
	_animation_melee_after_first = 0x11000074,
	_animation_melee_second = 0xc000075,
	_animation_melee_after_second = 0x11000076,
	_animation_melee_third = 0xc000077,
	_animation_melee_random_0 = 0xe000607,
	_animation_melee_random_1 = 0xe000608,
	_animation_melee_random_2 = 0xe000609,
	_animation_melee_random_3 = 0xe00060a,
	_animation_lunge = 0xa0005bb,
	_animation_lunge_strike = 0xb0005b2,
	_animation_airborne_lunge = 0x130005bc,
	_animation_airborne_lunge_strike = 0x140005b3,

	/* Markers used for sound, effects and unit actions. */
	_marker_unit_body = 0x40000bd,  /* where to aim at a unit */
	_marker_item_ground = 0xc0000c1,
	_marker_head = 0x4000095,
	_marker_unspecified = 0x600008a,
	_marker_grenade = 0x9000100,
	_marker_revival_hold_0 = 0xf0005b4,
	_marker_revival_hold_1 = 0xe0005b5,
	_marker_weapon_deployment = 0xc0006ad,

	/* Inputs read by new_hud_function_evaluate and player_appearance_get_function_value. */
	_hud_function_alternate_style = 0x90005ce,
	_hud_function_widget_input_0 = 0xa0005cf,
	_hud_function_widget_input_1 = 0xa0005d0,
	_hud_function_widget_input_2 = 0xa0005d1,
	_hud_function_widget_input_3 = 0xa0005d2,
	_hud_function_marker_opacity = 0xc0005cb,
	_hud_function_icon_timer_fraction = 0xc0005cc,
	_hud_function_marker_input = 0xd0005ca,
	_hud_function_marker_fill_fraction = 0xe0005cd,
	_hud_function_level_range_fraction = 0x11000600,
	_hud_function_appearance_one = 0xd0005ff,
	_hud_function_emblem_foreground = 0x170005fa,
	_hud_function_emblem_background = 0x170005fb,
	_hud_function_appearance_bit_0_clear = 0x180005fc,
	_hud_function_appearance_bit_1_sign = 0x1d0005fd,
	_hud_function_appearance_bit_2_sign = 0x1d0005fe,

	/* Save prefixes, default variant names and game types shown in the menus. */
	_saved_game_label_default_profile = 0x1b0006e8,
	_saved_game_label_profile = 0x1b0006e9,
	_saved_game_label_slayer = 0x130006ea,
	_saved_game_label_king_of_the_hill = 0x110006eb,
	_saved_game_label_race = 0x110006ec,
	_saved_game_label_oddball = 0x140006ed,
	_saved_game_label_juggernaut = 0x170006ee,
	_saved_game_label_headhunter = 0x170006ef,
	_saved_game_label_capture_the_flag = 0x100006f0,
	_saved_game_label_assault = 0x140006f1,
	_saved_game_label_territories = 0x180006f2,
	_saved_game_label_playlist = 0x150006f3,
	_variant_default_name_slayer = 0xe000780,
	_variant_default_name_oddball = 0xf000781,
	_variant_default_name_juggernaut = 0x12000783,
	_variant_default_name_king_of_the_hill = 0xc000782,
	_variant_default_name_capture_the_flag = 0xb00077f,
	_variant_default_name_assault = 0xf000785,
	_variant_default_name_territories = 0x13000784,
	_match_engine_label_capture_the_flag = 0x1000010d,
	_match_engine_label_slayer = 0x600010f,
	_match_engine_label_oddball = 0x7000110,
	_match_engine_label_king_of_the_hill = 0x10000111,
	_match_engine_label_juggernaut = 0xa000113,
	_match_engine_label_territories = 0xb000115,
	_match_engine_label_assault = 0x700010e,
	_match_engine_label_king_short = 0x4000237,
	_match_engine_label_ctf_short = 0x3000439
};

#endif
