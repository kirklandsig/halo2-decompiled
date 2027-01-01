# Values at odd addresses

An odd address here is one that the value's type does not allow, such as an address that is no multiple of 4 for a
4-byte value. The compiler calls it misaligned. As a number it can be even.

With `alignment` and `shift-base` in `--undefined`'s list the checker reports misaligned loads, stores, member calls
and uses of the address alone, as well as negative numbers shifted left. In the game's files the sorter sets these
aside as matching the console on x86. `alignment.tsv` has them by function, with what each place does at the odd
address:

| Column | What it means for a processor that refuses a value at an odd address |
| --- | --- |
| a value read or written | it stops in this function |
| a member function called | a read or write in the function called can stop it. The checker need not report it again |
| address only | no stop here: a field's address is taken or a reference bound |

The same findings in the port's own files are sorted as any other: that code is ours to mend. None came.

A system link fight gave 759 places in 155 functions of 48 files: 132 functions read or write a value there, 11
more call a member function, 12 only form an address; and 32 functions shift a negative number. A processor that
refuses such a read would stop while the title screen's map loads, at the first object that has an animation.

Nearly all are 4-byte values 2 past a multiple of 4, and they have few roots:

- the blocks an object carries after its record. The game's function that adds such a block (`object_memory_append`)
  places it by the alignment its caller asks for; the callers ask for none, but for the two blocks of node
  orientations, and a block of 10 bytes a region comes before the animation's and the unit's;
- a script's stack, where a frame's values follow its header of 14 bytes;
- the network's byte streams, read wherever their cursor stands;
- some blocks of the drawing code in the console's memory.

A 32-bit ARM processor (ARMv7) allows such a read or write for one word or one half at a time. It stops at a
floating-point load or store, at a pair of words and at several registers at once. The builds for ARM have
`-fmax-type-align=1` against that ([the flags](../../compat/docs/arm.md#compiler-targets)). Without it the game's files compiled for
one with clang, at three levels of optimization, stop in 42 of the 208 functions in which the run above and others
read or write such a value:

| What stops | Functions |
| --- | --- |
| a floating-point load or store, 33 functions | the script functions `hs_object_blend_named_value`, `hs_evaluate_primary_light`, `hs_evaluate_secondary_light`, `hs_lighting_set_ambient`, `hs_units_can_see_object`, `hs_shadow_marker_set`, `hs_unit_blend_named_channel`, `hs_device_change_power`, `hs_device_snap_position`, `hs_camera_set_view_angle`, `hs_screen_fade_from_color`, `hs_screen_fade_to_color`, `hs_cutscene_show_subtitle`, `hs_sound_play_impulse`, `hs_sound_class_fade_gain`, `hs_hud_fade`, `hs_effect_fade_saved_frame`, `hs_evaluate_combine_numeric_operands`; units and their animations: `biped_play_pivot_effect`, `unit_turn_direction_within_limits`, `unit_clamp_aim_direction`, `unit_action_exit_with_velocity`, `biped_on_footstep_event`, `unit_animation_play_hit_reaction`, `unit_adjust_node_orientations`, `animation_blend_by_speed`, `unit_animation_periodic_layer_update`, `unit_animation_channel_blend_update`, `channel_elapsed_seconds_get`, `unit_animation_periodic_layer_active`, `c_animation_channel_advance`, `overlay_channel_reset_playback`; and `material_choose_detail_pass` |
| two or more words the compiler reads with one instruction, 9 functions, optimized builds only | the script functions `hs_object_clear_named_value`, `hs_evaluate_object_attachment`, `hs_unit_play_animation`, `hs_unit_play_relative`, `hs_camera_play_relative_animation`, `hs_model_request_resources`; `unit_animation_advance_channels`, `network_session_player_add`, `render_model_choose_permutations` |

Seven more copy a real by whole words with this compiler, which another may do through a floating-point register:
`hs_unit_set_health_limits`, `hs_bloom_set_brightness_threshold`, `hs_bloom_set_strength`,
`unit_animation_stop_overlays`, `unit_animation_periodic_layer_reset`, `c_animation_channel::copy_from` and
`s_animation_state::channel_start`. This is read from the compiled code; nothing was run on such a processor.

The moves that need a 16-byte boundary are another matter: they stop an x86 too, and `port/runtime` makes them
itself (`sse_fixup.c`).
