# The picture's size and shape

For work on a larger or a wider picture: where the game counts on 640 by 480 dots. The tables name the game's functions,
with the file of `src/` that has them. A `g_` name is a variable. [The picture's pace](picture_and_clock.md)
is the page beside this one.

## The game's own wide setting

It is bit 0 (value 1) of the console's video flags. In the port `HALO2_PORT_WIDESCREEN=1` turns it on and has the window
[show the picture as 16:9](../../window/docs/picture.md#the-wide-picture) unless `HALO2_PORT_WINDOW_FIT=stretch`. The
default is off. `video_settings_read` copies bit 0 into `g_video_widescreen_enabled` at start-up. (Value 8 is the
progressive picture, `g_video_480p_enabled` and `g_video_progressive_enabled`; value 0x10 goes into
`g_video_letterbox_enabled`, which nothing reads; value 0x40 makes the 50 Hz standard 60 Hz.) The game goes on drawing
640 by 480 dots and expects the television to stretch them to 16:9. The wide setting affects six places in the game.
While the main menu is active and its scenery is loaded, only the first uses the setting.

| Function | File | With the wide setting |
|---|---|---|
| `render_device_create_basic` | render_device.cpp | tells the display that the blank picture at the start is a wide one. The device that the game draws with does not say so |
| `render_camera_get_projection_terms` | view_projection_and_weather.cpp | the projection's shape times 4/3: the view's height stays, its sides widen. In a cutscene the tangent is also times 3/4: the sides stay, top and bottom are cut |
| `cutscene_letterbox_get_rectangles` | cutscene_state.cpp | leaves out a cutscene's black bars (an eighth of the height each) |
| `render_draw_game_views` | render_frame_views.cpp | two views side by side, not one above the other. In a cutscene all players share one view |
| `new_hud_get_layout_size` | new_hud_state_and_layouts.cpp | in a window as wide or as high as the picture, but not both, the HUD's bottom right corner takes the smallest of the three sizes, not the middle one |
| `water_update_transform` | render_queue.cpp | the calculation uses 1.5 times the aspect ratio. A sheet wide enough keeps its width. A narrower one gets the required width plus 13 percent (see below) |

The game uses the same projection to decide what lies outside the view (`view_compute_projection_matrices`,
`planar_camera_from_view`, `frustum_build_from_camera`). With three players the first gets the left half
of the wide picture.

**The HUD, menus, text, screen effects and films** still use the 640 by 480 grid. Stretching the picture
makes them a third wider than before, at the same height.

**The sheet of water.** The safe area is the part of the picture a television was expected to show.
The projection includes the margins outside it. The console's calculation of the water's width leaves
them out, so on a PC the water can end short of the sides of the view.

With either setting, `water_update_transform` takes the projection's left and right
edges into account too. `console_results/water_sheet.cpp` checks the reach of the water in each
window for one to four players.

**For a wide picture with square dots**, `render_camera_get_projection_terms` already gets the wider
shape from the window. Applying the wide setting as well would multiply the width by another 4/3.
Keep the changes to the bars and split screen. In the projection, leave out the 4/3 factor on
the aspect ratio. Keep the 4/3 factor inside the cutscene calculation, where 0.5625 times 4/3
gives the required 3/4. Leave out the 1.5 factor in `water_update_transform`.

## How to read the rows

The last columns describe three separate changes to what the game draws.

- *16:9* adds dots across the picture, say 854 by 480, with square dots and the game's wide setting off.
- *Three times* triples both dimensions to 1920 by 1440.
- *Wider view* increases the angle of view at the same picture size.

Each entry says what happens if that part of the code stays as it is. A dash means no change is needed
there. The wide setting covers only the rows that say so.

## The picture and the other images drawn into

| Function | File | What it does | 16:9 | Three times | Wider view |
|---|---|---|---|---|---|
| `render_device_create_basic` | render_device.cpp | makes a device of 640 by 480 for one blank picture at the start. The game's own device (`render_device_configure`) gets its size from `render_set_screen_bounds`, below | only that picture keeps its size | the same | - |
| `frame_buffers_create` | render_device.cpp | headers that read front, back and depth picture as textures: 640 by 480, 2,560 bytes a row, written as numbers | effects read skewed rows | effects read a ninth of the picture, skewed | - |
| `render_target_create`, `render_target_create_permanent`, `render_target_create_temporary`, `render_target_get_size`, `render_targets_update`, `render_targets_initialize` | render_targets.cpp | the images drawn into, by [number](../../../include/rendering/render_targets.h). 1 and 18 use 640 by 480. 5, 6, 19 and 25 to 27 use 320 by 240 (blur, fog, distortion). 23 shares that much space but reads the current frame and has no drawing surface. 7 and 8 use 160 by 120 (glow). Shared memory uses fixed byte offsets (307,200, 92,160, 524,288, 65,536) | images of the old shape: glow and blur end short or stretch | the same, and glow and distortion a third as fine as the picture | - |
| the same, `small_render_targets_create` | render_targets.cpp, render_device.cpp | 9 reserves 512 by 512 for shadows. 10 to 12 use 128 by 128, 13 uses 256 by 256 with 3 levels. 15 uses 64 by 64; `small_render_targets_create` makes 16, 17 and 29 at 64 by 64 (29 shares 16). 21 and 22 use 512 by 256 for water's reflection and what is under it | - | shadows and water look coarse beside the picture | - |
| `render_target_clear_full_screen`, `render_target_clear`, `surface_select_with_viewport` | render_device.cpp | the part of an image drawn into: whole picture 640 by 480, 128 by 128, or the window times `g_render_viewport_scale` (1/16 to 1) | the right side stays empty | only the top left ninth is drawn | - |
| `texture_stage_set_engine_source` | render_device.cpp | tells a shader the size of an image that it reads, 640 by 480 for the frame and its depth | the shader reads the left part alone | it reads the top left ninth alone | - |
| `saved_screen_fade_draw` | render_device.cpp | copies the picture to image 18 | copy cut off | copy cut off | - |
| `back_buffer_swap` | render_device.cpp | shows the finished picture; can copy it into a bitmap first, no more of it than the bitmap holds | - | - | - |
| `screen_overlay_draw` | render_device.cpp | writes a gray image into the picture; not outside 640 by 480 | not drawn at the right | not drawn past 640, 480 | - |
| `render_view_is_full_screen` | render_filters_and_visibility.cpp | whether one player's window covers the whole picture: exactly 640 by 480. `render_view_draw_scene` asks it before the glow and the blur of what is far, `screen_effects_draw` before the level's own color filters | answers no: they are left out, as with several players | the same | - |
| `frame_apply_parameters` | render_device.cpp | begins a picture; a timed change of its brightness (`g_fog_gamma_weight`) only with one player in a window of exactly 640 by 480 | the change is not seen | the same | - |
| `render_view_set_constants` | render_device.cpp | the dots' scale for the vertex programs, by the window; 128 by 128 for the small images | - | - | - |
| `render_sky_reflection` | render_sky_reflection.cpp | draws the water's reflection into 512 by 256 with the view's own projection turned over | - | coarse | - |
| `light_shadow_set_constants` | light_shadow_constants.cpp | the image of a light's shadows, 128 to 512 dots by how wide the light reaches; an object's own shadow has 128 | - | coarse shadows | - |

## Windows, safe area, split screen

| Function | File | What it does | 16:9 | Three times | Wider view |
|---|---|---|---|---|---|
| `render_set_screen_bounds` | shader_pass_parameters.cpp | the screen's and the safe area's rectangle from `g_render_screen_base_width` (640) and `g_render_screen_base_height` (480): **the one place to change the size for most of the game** | HUD and windows stay left | they stay in the top left ninth | - |
| `render_device_initialize` | render_device.cpp | the safe area's margins: 48 at the sides, 36 above and below; progressive 32 and 24 | margins of a television, more than a monitor needs; fewer change the angle of view (`render_camera_get_clip_bounds`) | a third as wide | - |
| `split_screen_choose_grid`, `split_screen_place_view`, `split_screen_get_view_bounds` | view_projection_and_weather.cpp, shader_pass_parameters.cpp | windows on a grid of halves that touch. What is laid out in each keeps 4 dots from the split | - | thin gap | - |
| `render_view_initialize` | render_view_setup.cpp | one player's window from grid and layout | - | - | - |
| `render_draw_game_views` | render_frame_views.cpp | how two windows lie (covered by the wide setting) | one above the other: each 3.6 to 1 | - | - |
| `view_camera_from_placement` | view_projection_and_weather.cpp | the angle of a window: times 0.785, 0.5 for one twice as wide as the screen's shape, 0.8 for one half as wide | - (it goes by the grid, not by dots) | - | see [Angle of view](#angle-of-view) |
| `render_camera_get_clip_bounds` | view_projection_and_weather.cpp | the view's box from window and safe area: **the angle of view counts over the height of the safe area**, and the margins show more. Offsets are parts of 640 and 480 and grow with the picture | - | the view gets a tenth narrower if the margins stay 36 dots; without margins 15 percent | - |
| `split_screen_draw_dividers` | interface_quads.cpp | the lines between the windows: 239 to 241, 319 to 321, up to 640 and 480 | line off the middle, too short | the same | - |
| `ui_get_split_screen_offset` | ui_drawing_and_resources.cpp | moves the pause menu into a quarter or half window: it knows them by a width of 320 or a height of 240 | stacked halves keep their vertical shift and quarters lose only the horizontal shift | neither shift is made | - |
| `camera_request_visible_resources` | view_projection_and_weather.cpp | a view of 640 by 480 with margins of 48 that finds what has to be loaded ahead | parts at the sides load late | - | parts at the sides load late |

## Screen effects

| Function | File | What it does | 16:9 | Three times | Wider view |
|---|---|---|---|---|---|
| `screen_transition_render` | render_lights_shadows_sky.cpp | the menus' change of screen, 640 by 480 | stops short at the right | in the top left ninth | - |
| `screen_transition_vertex` | fullscreen_passes.cpp | the corners of the menus' change of screen, by the rectangle it is given. Only its distortion multiplies by 640 and 480, and `screen_transition_render` turns the distortion off | - | - | - |
| `screen_transition_draw_rotating_layers`, `screen_transition_draw_bitmap` | fullscreen_passes.cpp | effects around the middle at 320, 240 | off the middle | far off | - |
| `screen_transition_draw_scrolling_strips` | fullscreen_passes.cpp | five moving strips across 0 to 640 at the height 240 | too short | the same | - |
| `exposure_sample_vertex` | fullscreen_passes.cpp | the brightness count's picture of 64 by 48, made from the whole window | - | - | - |
| `screen_quad_draw` | fullscreen_passes.cpp | an effect's rectangle: the caller's, else the window, or 640 by 480 in a scaled view that is drawn into image 18 or 20 | cut off in those two | the same | - |
| `screen_grid_draw`, `exposure_sample_draw`, `exposure_curve_build` | fullscreen_passes.cpp | effects over the window's rectangle | - | - | - |
| `render_filter_blur`, `screen_quad_draw_textures` | render_filters_and_visibility.cpp, fullscreen_passes.cpp | blur by steps of dots of the small images | - | a third as wide (if the images grow) | - |
| `crosshair_capture_draw`, `crosshair_capture_vertex` | fullscreen_passes.cpp | copies the screen around the crosshair into an image of 64 by 64, for the scope | - | coarse | - |
| `immediate_draw_begin_screen`, `interface_quad_set_material`, `solid_rectangle_begin`, `weather_layer_draw`, `render_project_sphere_to_screen` | render_device.cpp, render_lights_shadows_sky.cpp | from dots to the picture by the window's size (fog, screen images, lens flares) | - | flares and images sized in dots get small | - |
| `disc_error_set_overlay` | disc_error_overlay.cpp | an image centered on 640 by 480 | off the middle | far off | - |

## HUD, text and menus

All their places and sizes are dots, and most of them are in the maps' own data, laid out for 640 by 480. Changing the
code's numbers is not enough: a larger or wider picture needs one scale and one offset between these dots and the
picture.

| Function | File | What it does | 16:9 | Three times | Wider view |
|---|---|---|---|---|---|
| `new_hud_get_anchor_position` | new_hud_anchors.cpp | the HUD's anchors: corners of the safe area, middle, crosshair, a followed point | right as soon as the safe area is | - | - |
| `new_hud_get_layout_size`, `new_hud_draw_text_widget` | new_hud_state_and_layouts.cpp, new_hud_text_drawing.cpp | which of three HUD sizes (window under 640 or 480 dots) and its offsets from the maps | - | a quarter window (960 by 720) counts as a whole screen | - |
| `hud_marker_draw`, `hud_marker_draw_pointer`, `hud_marker_draw_icons`, `player_marker_build` | hud_marker_projection.cpp, hud_marker_pointer.cpp, hud_marker_icons.cpp, player_hud_markers.cpp | arrows and icons over players and targets: size in dots, less when far away. One for something out of the view stands on an ellipse as large as the safe area | - | a third as large | - |
| `player_name_draw_label` | game_engine_shared_rules.cpp | a player's name, 300 dots to each side; the font by the number of windows | - | narrow and small | - |
| `text_draw_characters`, `text_draw_string` | render_device.cpp | text: letters dot by dot | - | a third as large | - |
| `ui_draw_rectangle_outline`, `ui_project_point` | ui_drawing_and_resources.cpp | a menu's parts in depth, around the middle of the given rectangle | right with the right rectangle | parts a third as far apart | - |
| `small_render_targets_create`, `motion_sensor_render`, `motion_sensor_begin_blips`, `motion_sensor_finish_and_composite` | render_device.cpp, radar_blips.cpp, radar_blip_rendering.cpp | the motion sensor's image, 64 by 64 | - | coarse | - |

## Angle of view

The maps and `g_camera_default_fov` give the horizontal angle for a 4:3 picture.
`camera_view_build_from_axes` and `camera_observer_build_view` set the aspect ratio to 4:3.
`camera_view_update_projection` uses that ratio to find the vertical angle.

**Keep the 4:3 ratio in that calculation.** `render_camera_get_projection_terms` uses the vertical
angle and the window's actual shape, so a wider window shows more at the sides. Using the wider
ratio in both calculations would cut off the top and bottom.

| Function | File | What it does | Wider view |
|---|---|---|---|
| `player_control_zoomed_view_angle` | player_control_view.cpp | the player's angle: the unit's from the maps, else `g_camera_default_fov`; divided by the scope's magnification if the result lies strictly between about 1.8 and 178.2 degrees. **The place for a setting of the player's angle** (before the magnification, so that the scope keeps its own) | - |
| `camera_observer_build_view`, `camera_apply_player_look` | camera_observer_motion.cpp, unit_cameras.cpp | hold a camera's angle between 1 and 110 degrees, the first by `g_camera_minimum_fov` and `g_camera_maximum_fov`, the second, for the player's own view, by `g_first_person_camera_minimum_fov` and `g_first_person_camera_maximum_fov`. The first has 4:3 as a number | both limits cut the angle |
| `camera_view_build_from_axes`, `camera_view_update_projection` | camera_observer_motion.cpp | the width's angle into the height's, with 4:3 as a number; the angle over `g_camera_default_fov`, by which distances count (`g_render_view_storage.camera.scale`) | - |
| `camera_build_first_person_command`, `camera_follow_update`, `camera_free_on_update`, `camera_orbit_on_update`, `camera_spectator_initialize`, `camera_spectator_on_update`, `camera_scripting_on_director_update` | unit_cameras.cpp, camera_free_and_orbit.cpp, camera_director_and_spectator.cpp, cutscene_camera_motion.cpp | the angle that each camera asks for (first person, free, following, dead, cutscene) | leave the cutscene's as it is: the scenes are made for it |
| `view_camera_from_placement` | view_projection_and_weather.cpp | the angle where there is no camera, `g_view_default_horizontal_fov` with 3/4 as a number; the windows' factors | - |
| `layered_fog_update`, `weather_fog_layers_update` | view_projection_and_weather.cpp, render_lights_shadows_sky.cpp | layers of weather and fog sized by the angle's tangent | - (they follow) |
| `water_update_transform` | render_queue.cpp | the sheet of water; half the angle counts up to 0.78 (44.7 degrees) | - (the port goes by the view's edges as well) |
| `object_render_batch_setup`, `object_choose_detail_level` | object_render_setup.cpp, render_lights_shadows_sky.cpp | which model by distance times `g_render_view_storage.camera.scale`, the angle's scale | a wider angle takes coarser models nearer, as it should |

The hand and weapon in the player's view go through the same projection, so a wider angle makes them smaller and shows
where the arms end. They need an angle of their own.

## What is drawn, and how fine

| Function | File | What it does | 16:9 | Three times | Wider view |
|---|---|---|---|---|---|
| `visibility_submit_object`, `visibility_submit_instances` | visible_object_submit.cpp, visibility_query.cpp | an object's size in dots, by the projection's scale for the window's height (`g_render_view_storage.projection.scale.y`). A repeated piece of the level fades in as its adjusted diameter grows from 25 to 32 dots. For a radius below 0.13 the game multiplies the diameter by 1.75 first | - | such pieces stay to three times the distance: right for the picture, more to draw | they go sooner |
| `object_get_distance_fades` | render_lights_shadows_sky.cpp | fades objects by distance times the angle's scale | - | they go where they did, and it shows more | they go sooner |
| `material_choose_detail_pass`, `render_queue_add_surface` | render_queue.cpp | the shader's detail by size in dots over the window's height (`g_material_detail_scales`). Some callers give 640 for "large": `object_widgets_submit_for_draw`, `assault_queue_site_ring`, `hill_queue_ring` | - | what these callers draw gets coarser shaders, the rest keeps its own | - |
| `visible_geometry_add` | visible_geometry_add.cpp | keeps the size in dots, a quarter of it, in one byte | - | everything from 1,020 dots up counts as equal | - |
| `object_render_state_update_lighting` | object_lighting_update.cpp | how often an object's light is made new, by its dots (400, 200, 100, 50, 10) | - | more often: more work | - |
| `weather_particles_render` | view_projection_and_weather.cpp | rain and snow; lines so many dots wide | - | lines a third as wide | - |
| `render_set_split_screen_detail` | render_lights_shadows_sky.cpp | one view scales surface size by 0.85, two or three by 0.3 and four by 0.25. Split views lose shadows and glow. With `HALO2_PORT_MODEL_DETAIL` set to **three** or **four**, one view uses those rules too. `HALO2_PORT_SPLIT_SCREEN_DETAIL=1` restores the material scale to 0.85 and keeps the simpler models (`console_results/split_screen_detail.cpp`) | - | - | - |
| `light_transfer_light_object` | fullscreen_passes.cpp | caches lighting for up to 24 objects per picture at the first window's detail. In another window, parts missing at that detail can look flat. With `HALO2_PORT_SPLIT_SCREEN_DETAIL=1` a change of detail makes the game light the object again (`console_results/light_in_a_second_window.cpp`) | - | - | - |
| `render_project_point_to_screen` | render_light_setup.cpp | from the world to the window's dots | - | - | - |
