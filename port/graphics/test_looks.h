/* port/graphics/test_looks.h lets tests read device counters and pixels outside the game's locks
   and change device settings. The game makes none of these calls.
   When a second thread draws (graphics_second.h), the macros below make the thread that queues
   calls wait until every queued call has run. Calls without a macro get no such wait here. */
#ifndef PORT_GRAPHICS_TEST_LOOKS_H
#define PORT_GRAPHICS_TEST_LOOKS_H

#include "graphics_test_calls.h"

/* What port_vulkan_pipeline_counts counts, by its places. RELEASED_USED counts drawing table entries given back,
   including those that use an open pipeline. RELEASED_UNUSED counts pipelines the periodic check releases
   before a draw takes them.
   REBUILT counts attempts to record a shape whose hash is already on file in memory for this run.
   The last two are of the pipelines that are kept,
   with a draw and without. */
enum { RELEASED_USED, RELEASED_UNUSED, REBUILT, HELD_USED, HELD_UNUSED, PIPELINE_COUNTS };

/* Each macro waits and then calls the function of the same name. The preprocessor does not expand that name again.
   A function of graphics_test_calls.h with no line here does not wait. */
#define port_backend_counts(...) (port_calls_finish(), port_backend_counts(__VA_ARGS__))
#define port_backend_depth_counts(...) (port_calls_finish(), port_backend_depth_counts(__VA_ARGS__))
#define port_backend_draw_counts(...) (port_calls_finish(), port_backend_draw_counts(__VA_ARGS__))
#define port_backend_read_back_buffer(...) (port_calls_finish(), port_backend_read_back_buffer(__VA_ARGS__))
#define port_backend_read_depth_buffer(...) (port_calls_finish(), port_backend_read_depth_buffer(__VA_ARGS__))
#define port_busy_counts(...) (port_calls_finish(), port_busy_counts(__VA_ARGS__))
#define port_eye_counts(...) (port_calls_finish(), port_eye_counts(__VA_ARGS__))
#define port_frames_choose(...) (port_calls_finish(), port_frames_choose(__VA_ARGS__))
#define port_frames_counts_of(...) (port_calls_finish(), port_frames_counts_of(__VA_ARGS__))
#define port_frames_kept_back(...) (port_calls_finish(), port_frames_kept_back(__VA_ARGS__))
#define port_level_passes(...) (port_calls_finish(), port_level_passes(__VA_ARGS__))
#define port_level_state_of(...) (port_calls_finish(), port_level_state_of(__VA_ARGS__))
#define port_outside_choose(...) (port_calls_finish(), port_outside_choose(__VA_ARGS__))
#define port_outside_counts_of(...) (port_calls_finish(), port_outside_counts_of(__VA_ARGS__))
#define port_own_passes(...) (port_calls_finish(), port_own_passes(__VA_ARGS__))
#define port_passed_counts_of(...) (port_calls_finish(), port_passed_counts_of(__VA_ARGS__))
#define port_passed_fog(...) (port_calls_finish(), port_passed_fog(__VA_ARGS__))
#define port_passed_others(...) (port_calls_finish(), port_passed_others(__VA_ARGS__))
#define port_passed_totals(...) (port_calls_finish(), port_passed_totals(__VA_ARGS__))
#define port_passed_unset_of(...) (port_calls_finish(), port_passed_unset_of(__VA_ARGS__))
#define port_pixel_kind_counts(...) (port_calls_finish(), port_pixel_kind_counts(__VA_ARGS__))
#define port_pixel_layers_nearer_choose(...) (port_calls_finish(), port_pixel_layers_nearer_choose(__VA_ARGS__))
#define port_pixel_past_level0_count() (port_calls_finish(), port_pixel_past_level0_count())
#define port_program_code_counts(...) (port_calls_finish(), port_program_code_counts(__VA_ARGS__))
#define port_program_four_counts(...) (port_calls_finish(), port_program_four_counts(__VA_ARGS__))
#define port_program_wide_counts(...) (port_calls_finish(), port_program_wide_counts(__VA_ARGS__))
#define port_queued_copy_counts(...) (port_calls_finish(), port_queued_copy_counts(__VA_ARGS__))
#define port_raster_lists_bytes(...) (port_calls_finish(), port_raster_lists_bytes(__VA_ARGS__))
#define port_raster_number_from(...) (port_calls_finish(), port_raster_number_from(__VA_ARGS__))
#define port_resource_wait_counts(...) (port_calls_finish(), port_resource_wait_counts(__VA_ARGS__))
#define port_stop_begin(...) (port_calls_finish(), port_stop_begin(__VA_ARGS__))
#define port_stop_counts_get(...) (port_calls_finish(), port_stop_counts_get(__VA_ARGS__))
#define port_stop_end(...) (port_calls_finish(), port_stop_end(__VA_ARGS__))
#define port_stream_counts(...) (port_calls_finish(), port_stream_counts(__VA_ARGS__))
#define port_stream_plan_counts(...) (port_calls_finish(), port_stream_plan_counts(__VA_ARGS__))
#define port_stream_parts_choose(...) (port_calls_finish(), port_stream_parts_choose(__VA_ARGS__))
#define port_stream_parts_counts(...) (port_calls_finish(), port_stream_parts_counts(__VA_ARGS__))
#define port_stream_reuse_counts(...) (port_calls_finish(), port_stream_reuse_counts(__VA_ARGS__))
#define port_stream_rows_counts(...) (port_calls_finish(), port_stream_rows_counts(__VA_ARGS__))
#define port_surface_taken(...) (port_calls_finish(), port_surface_taken(__VA_ARGS__))
#define port_swizzled_counts(...) (port_calls_finish(), port_swizzled_counts(__VA_ARGS__))
#define port_swizzled_shape_counts(...) (port_calls_finish(), port_swizzled_shape_counts(__VA_ARGS__))
#define port_target_places_counts(...) (port_calls_finish(), port_target_places_counts(__VA_ARGS__))
#define port_target_window_answer_counts(...) (port_calls_finish(), port_target_window_answer_counts(__VA_ARGS__))
#define port_time_passes(...) (port_calls_finish(), port_time_passes(__VA_ARGS__))
#define port_visibility_counts(...) (port_calls_finish(), port_visibility_counts(__VA_ARGS__))
#define port_vulkan_blending_shapes(...) (port_calls_finish(), port_vulkan_blending_shapes(__VA_ARGS__))
#define port_vulkan_block_counts(...) (port_calls_finish(), port_vulkan_block_counts(__VA_ARGS__))
#define port_vulkan_carry_counts(...) (port_calls_finish(), port_vulkan_carry_counts(__VA_ARGS__))
#define port_vulkan_checking(...) (port_calls_finish(), port_vulkan_checking(__VA_ARGS__))
#define port_vulkan_corner_pieces(...) (port_calls_finish(), port_vulkan_corner_pieces(__VA_ARGS__))
#define port_vulkan_depth_carried(...) (port_calls_finish(), port_vulkan_depth_carried(__VA_ARGS__))
#define port_vulkan_depth_colour_counts(...) (port_calls_finish(), port_vulkan_depth_colour_counts(__VA_ARGS__))
#define port_vulkan_depth_reading_shapes(...) (port_calls_finish(), port_vulkan_depth_reading_shapes(__VA_ARGS__))
#define port_vulkan_end(...) (port_calls_finish(), port_vulkan_end(__VA_ARGS__))
#define port_vulkan_given_left_out(...) (port_calls_finish(), port_vulkan_given_left_out(__VA_ARGS__))
#define port_vulkan_images_dropped(...) (port_calls_finish(), port_vulkan_images_dropped(__VA_ARGS__))
#define port_vulkan_level_counts(...) (port_calls_finish(), port_vulkan_level_counts(__VA_ARGS__))
#define port_vulkan_level_handed(...) (port_calls_finish(), port_vulkan_level_handed(__VA_ARGS__))
#define port_vulkan_lookup_counts(...) (port_calls_finish(), port_vulkan_lookup_counts(__VA_ARGS__))
#define port_vulkan_loss_counts(...) (port_calls_finish(), port_vulkan_loss_counts(__VA_ARGS__))
#define port_vulkan_lost(...) (port_calls_finish(), port_vulkan_lost(__VA_ARGS__))
#define port_vulkan_merge_choose(...) (port_calls_finish(), port_vulkan_merge_choose(__VA_ARGS__))
#define port_vulkan_merge_counts(...) (port_calls_finish(), port_vulkan_merge_counts(__VA_ARGS__))
#define port_vulkan_on(...) (port_calls_finish(), port_vulkan_on(__VA_ARGS__))
#define port_vulkan_on_other_card(...) (port_calls_finish(), port_vulkan_on_other_card(__VA_ARGS__))
#define port_vulkan_out_of_turn(...) (port_calls_finish(), port_vulkan_out_of_turn(__VA_ARGS__))
#define port_vulkan_own_counts(...) (port_calls_finish(), port_vulkan_own_counts(__VA_ARGS__))
#define port_vulkan_pipeline_counts(...) (port_calls_finish(), port_vulkan_pipeline_counts(__VA_ARGS__))
#define port_vulkan_pixel_counts(...) (port_calls_finish(), port_vulkan_pixel_counts(__VA_ARGS__))
#define port_vulkan_room(...) (port_calls_finish(), port_vulkan_room(__VA_ARGS__))
#define port_vulkan_room_asks(...) (port_calls_finish(), port_vulkan_room_asks(__VA_ARGS__))
#define port_vulkan_shaders_written(...) (port_calls_finish(), port_vulkan_shaders_written(__VA_ARGS__))
#define port_vulkan_shader_counts(...) (port_calls_finish(), port_vulkan_shader_counts(__VA_ARGS__))
#define port_vulkan_shadow_raw_counts(...) (port_calls_finish(), port_vulkan_shadow_raw_counts(__VA_ARGS__))
#define port_vulkan_shapes_counts(...) (port_calls_finish(), port_vulkan_shapes_counts(__VA_ARGS__))
#define port_vulkan_state_stale(...) (port_calls_finish(), port_vulkan_state_stale(__VA_ARGS__))
#define port_vulkan_texture_byte_counts(...) (port_calls_finish(), port_vulkan_texture_byte_counts(__VA_ARGS__))
#define port_vulkan_texture_compare_counts(...) (port_calls_finish(), port_vulkan_texture_compare_counts(__VA_ARGS__))
#define port_vulkan_texture_four_counts(...) (port_calls_finish(), port_vulkan_texture_four_counts(__VA_ARGS__))
#define port_vulkan_texture_room_counts(...) (port_calls_finish(), port_vulkan_texture_room_counts(__VA_ARGS__))
#define port_vulkan_waits_of(...) (port_calls_finish(), port_vulkan_waits_of(__VA_ARGS__))

#endif
