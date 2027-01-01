# Drawing a frame

The renderer normally draws one view for each local player and a last one for the interface.
A view has a camera and its part of the screen. The loaded section of a level is divided into regions called
clusters. The renderer searches from the camera's cluster through openings called portals to find what may be visible.
It draws a view in passes. One pass handles one part of the picture, such as baked light, shadows or fog.

## How it works

1. **Views.** Unless the main loop is suspended, [`main_loop_run_frame`](../main/main_loop_frame.cpp) calls
   [`render_draw_and_present_frame`](render_frame_views.cpp).
   When the game is running with an active level section and the simulation is not waiting to start,
   `render_draw_game_views` sets up one to four player views and the interface view.
   During a cutscene the players share one view. [`draw_all_views`](fullscreen_passes.cpp) then draws the views in order.
   Without a running game or active section, or while waiting for the simulation,
   `render_draw_interface_only` sets up a single full-screen view.

2. **Place, sky and fog.** [`render_player_view`](fullscreen_passes.cpp) finds the camera's cluster and its sky.
   [`fog_state_compute_for_view`](fog_view_state.cpp) blends the fog around the camera. Without a sky or fog from a plane,
   opaque fog can shorten the camera's view. `render_world_view` draws the scene unless a transition or blackout skips it.
   Then come the local user's heads-up display, if any, the screen flash and menu windows. An open movie replaces these steps. It is centered unless set to stretch.

3. **Visibility.** [`render_view_build_visibility`](render_visibility_lists.cpp) calls
   [`visibility_build_for_camera`](render_first_person_geometry.cpp). Follow three calls there.
   [`visibility_query_run`](visibility_query.cpp) finds clusters, objects, lights and copies of level geometry in view.
   [`visible_geometry_collect`](render_visibility_lists.cpp) builds the list of geometry to draw.
   [`visible_entries_mark_parts`](visible_geometry_parts.cpp) tests smaller groups of triangles where needed.

4. **Queues.** [`render_queues_build`](render_device.cpp) queues the marked parts.
   [`render_queue_collect_records`](render_queue.cpp) sorts a batch of requests for one pass by shader, except for light
   transfer, which groups them by geometry. Light transfer uses weights stored at a model's vertices to light it.
   [`shader_pass_apply`](shader_pass_parameters.cpp) sets the textures, constants and device states of a material.

5. **Passes.** [`render_view_passes`](render_lights_shadows_sky.cpp) gives the drawing order. The numbers in
   [`render_modes.h`](../../include/rendering/render_modes.h) identify passes. They do not give their order.
   - drawing to an offscreen surface
   - lightmaps (lighting stored with the level), then light transfer on models
   - the shadows of objects
   - the dynamic lights. Each light drawn searches for what it reaches. Only nonspherical lights can draw a shadow map first.
   - sky, fog layers and [water](#sky-water-and-lens-flares). Fog sheets follow the water or the transparent queue
   - weather and the queue of transparent items, liquids among them, sorted by type and then by a plane or by depth
   - first-person models with their lights and fog
   - glow, the level's own screen effects and lens flares

   Decals, marks on surfaces, come before and after the dynamic lights. With depth blur,
   [`render_view_draw_scene`](render_device.cpp) can draw a full-screen view in two layers, far first, then near.
   Both layers skip lens flares and the level's own screen effects. The near layer also skips the sky,
   scene fog layers and sheets, and the remaining screen effects.
   Each layer has its own blur strength.

6. **Present.** `render_draw_and_present_frame` waits if needed until one vertical blank before the target refresh.
   It requests a swap only if both the texture and geometry cache wait counters were zero or less before the wait.
   Follow [the port's graphics device](../../port/graphics/README.md#how-a-frame-is-drawn) to the display.

## Where to start

- [render_lights_shadows_sky.cpp](render_lights_shadows_sky.cpp) shows the frame's order in `render_view_passes`, near
  the end. See [the passes and their order](#the-passes-and-their-order).
- [visibility_query.cpp](visibility_query.cpp) shows what the searches for a camera, a light and a shadow share. See
  [visibility](#visibility-what-a-camera-or-light-can-see).
- [dynamic_lights.cpp](dynamic_lights.cpp) shows how lights are made, move and fade. `light_draw_ranked_lights` and
  `object_shadows_render` in [render_lights_shadows_sky.cpp](render_lights_shadows_sky.cpp) draw [lights and
  shadows](#lights-and-shadows).
- [object_surface_lighting.cpp](object_surface_lighting.cpp) shows how an object takes its light from
  [the level's lightmaps](#lightmaps-and-the-lighting-of-objects).
- [texture_cache_bitmaps.cpp](texture_cache_bitmaps.cpp) shows how [textures](#textures-and-bitmaps) get into memory.
- [fog_view_state.cpp](fog_view_state.cpp) shows how the [fog](#fog) of a view comes together.
- [render_device.cpp](render_device.cpp) lists its subjects at the top, from vertex streams to text.

Particles, decals and trails are in [effects](../effects/README.md), the heads-up display is in
[menus_and_screens/hud](../menus_and_screens/hud/README.md).
The notes explain [axes and bounds](../../docs/notes/axes_and_bounds.md),
[light at a surface](../../docs/notes/surface_lighting.md),
[the rotation of directional light](../../docs/notes/lighting_rotation.md),
[depth fading](../../docs/notes/depth_ramp.md) and [screen rectangles](../../docs/notes/screen_quads.md).

## The files

### The frame and its views

| File | What it holds |
| --- | --- |
| [render_frame_views.cpp](render_frame_views.cpp) [.h](../../include/rendering/render_frame_views.h) | Arranges player and interface views, draws them and presents the frame |
| [fullscreen_passes.cpp](fullscreen_passes.cpp) [.h](../../include/rendering/fullscreen_passes.h) | Draws player views, lights models and applies fog, exposure and screen transitions |
| [render_view_setup.cpp](render_view_setup.cpp) [.h](../../include/rendering/render_view_setup.h) | Gives a view its part of the screen, a camera to search with and one to draw with |
| [view_projection_and_weather.cpp](view_projection_and_weather.cpp) [.h](../../include/rendering/view_projection_and_weather.h) | Places split-screen views, projects the scene, animates fog and draws weather particles |
| [weather_particles.h](../../include/rendering/weather_particles.h) | Settings for wind, particle motion and drifting fog in each player's view |
| [render_single_views.cpp](render_single_views.cpp) [.h](../../include/rendering/render_single_views.h) | Draws shared overlays, interface-only frames and model previews inside menus |
| [render_view_storage.h](../../include/rendering/render_view_storage.h) | Current view's camera, projection, player context and lighting flags |
| [view_context_storage.h](../../include/rendering/view_context_storage.h) | Current player, camera location, visible sky and fog settings |
| [camera_storage.h](../../include/rendering/camera_storage.h) | Camera, viewport, clipping, screen crop and television safe area records |
| [projection_storage.h](../../include/rendering/projection_storage.h) | Camera transforms, projection matrix and screen scale for the current view |
| [render_view_records.h](../../include/rendering/render_view_records.h) | Camera position and viewport bounds for projecting world locations onto the screen |
| [frame_storage.h](../../include/rendering/frame_storage.h) | Active view records for the camera, projection, fog, screen flash and exposure |
| [saved_frames_storage.h](../../include/rendering/saved_frames_storage.h) | Stack records preserving camera, projection, fog and screen effects between views |
| [render_memory.h](../../include/rendering/render_memory.h) | Shared frame storage and allocation calls for node matrices and lighting |
| [split_screen_detail.h](../../include/rendering/split_screen_detail.h) | PC setting that gives split-screen windows the material detail of a single view |

### The passes and their order

| File | What it holds |
| --- | --- |
| [render_lights_shadows_sky.cpp](render_lights_shadows_sky.cpp) [.h](../../include/rendering/render_lights_shadows_sky.h) | Orders and draws scene passes for lighting, shadows, sky, weather and screen effects |
| [render_modes.h](../../include/rendering/render_modes.h) | Render pass records specifying the draw queue, target and buffers to clear |
| [render_mode_pass.h](../../include/rendering/render_mode_pass.h) | Calls to select a drawing target, clear it and draw queued geometry |
| [render_queue.cpp](render_queue.cpp) [.h](../../include/rendering/render_queue.h) | Sorts and draws visible surfaces by pass and draws [water](#sky-water-and-lens-flares) |
| [render_queue_sources.h](../../include/rendering/render_queue_sources.h) | Material queue records for the camera view, illuminated surfaces and shadow casters |
| [render_sort_type.cpp](render_sort_type.cpp) [.h](../../include/rendering/render_sort_type.h) | Finds the place of a transparent material in the drawing order, 0 to 3 |
| [material_surface_passes.h](../../include/rendering/material_surface_passes.h) | Calls and callbacks to select material passes and draw transparent surface layers |
| [render_depth_layer.cpp](render_depth_layer.cpp) [.h](../../include/rendering/render_depth_layer.h) | Sets the depth limits and the target of a layer of depth blur |
| [depth_of_field_layers.h](../../include/rendering/depth_of_field_layers.h) | Near and far layer settings for depth of field and depth buffer limits |
| [render_filters_and_visibility.cpp](render_filters_and_visibility.cpp) [.h](../../include/rendering/render_filters_and_visibility.h) | Applies shader settings and screen filters, samples lighting and tests water and flare visibility |
| [screen_quad_parameters.h](../../include/rendering/screen_quad_parameters.h) | Vertex attributes and texture coordinates for full-screen rectangles and grids |
| [screen_effects.h](../../include/rendering/screen_effects.h) | Definitions of the screen effects that a level names, their shader passes and blur settings |
| [screen_transition.h](../../include/rendering/screen_transition.h) | Screen transition timing and progress shared by menus and the renderer |
| [screen_transition_drawing.h](../../include/rendering/screen_transition_drawing.h) | Screen transition settings for blur, zoom, distortion, blending and render targets |

### Visibility: what a camera or light can see

| File | What it holds |
| --- | --- |
| [visibility_query.cpp](visibility_query.cpp) [.h](../../include/rendering/visibility_query.h) | Finds geometry and objects for each search and collects lights for the camera |
| [visibility_query_record.h](../../include/rendering/visibility_query_record.h) | Visibility search settings, result lists, cluster masks and overlapping view volumes |
| [visible_item_list.cpp](visible_item_list.cpp) [.h](../../include/rendering/visible_item_list.h) | One list of a visibility query: the clusters, lights, objects or instances that it found |
| [visibility_object_lists.cpp](visibility_object_lists.cpp) [.h](../../include/rendering/visibility_object_lists.h) | Restricts shadows to one caster and its receivers and fills menu scene lists |
| [masked_list.cpp](masked_list.cpp) | Calls a function for each visible item whose flags share a bit with a mask, or for all |
| [render_visibility_lists.cpp](render_visibility_lists.cpp) [.h](../../include/rendering/render_visibility_lists.h) | Lists the geometry for the view, lights and shadows, prepares object models and draws decals |
| [visible_clusters.h](../../include/rendering/visible_clusters.h) | Search cameras, visible clusters and the portal windows through which they appear |
| [visible_cluster_mask.h](../../include/rendering/visible_cluster_mask.h) | Record of clusters visible to any camera in the current frame |
| [frustum_projection.cpp](frustum_projection.cpp) [.h](../../include/rendering/frustum_projection.h) | Builds view frustums and projects spheres, line segments and other frustums onto a view |
| [frustum_set.cpp](frustum_set.cpp) [.h](../../include/rendering/frustum_set.h) | Tests a sphere against a cluster's view volumes across all search cameras |
| [frustum_sphere_test.cpp](frustum_sphere_test.cpp) [.h](../../include/rendering/frustum_sphere_test.h) | Tests six planes for exclusion but ignores the near plane for containment |
| [projection_outline.h](../../include/rendering/projection_outline.h) | Corner records for the projected outlines of camera views and light beams |
| [light_visibility_storage.h](../../include/rendering/light_visibility_storage.h) | Visibility results shared by light and shadow passes, separate from the camera's results |
| [light_marks_storage.h](../../include/rendering/light_marks_storage.h) | Visibility stamps that prevent counting the same light in multiple clusters |

### The list of visible geometry

| File | What it holds |
| --- | --- |
| [visible_geometry_add.cpp](visible_geometry_add.cpp) [.h](../../include/rendering/visible_geometry_add.h) | Adds clusters, instances and model sections to the visible list with depth and fading |
| [visible_geometry_list.h](../../include/rendering/visible_geometry_list.h) | Camera and light entries, projected sizes, replacement materials and transparent depth groups |
| [visible_geometry_entries.h](../../include/rendering/visible_geometry_entries.h) | Visible geometry records and lists of first-person geometry for each light |
| [visible_geometry_frustums.cpp](visible_geometry_frustums.cpp) [.h](../../include/rendering/visible_geometry_frustums.h) | Marks subparts visible through any of a cluster's view volumes |
| [visible_geometry_parts.cpp](visible_geometry_parts.cpp) [.h](../../include/rendering/visible_geometry_parts.h) | Chooses sphere or view tests and queues parts belonging to a depth group |
| [visible_object_submit.cpp](visible_object_submit.cpp) [.h](../../include/rendering/visible_object_submit.h) | Submits overlays before ordinary models and walks attached objects |
| [depth_groups_layout_checks.h](../../include/rendering/depth_groups_layout_checks.h) | Checks at compile time where the depth groups sit in the list of visible geometry |

### Models and repeated geometry

| File | What it holds |
| --- | --- |
| [object_render_setup.cpp](object_render_setup.cpp) [.h](../../include/rendering/object_render_setup.h) | Chooses model detail and decides which shield and camouflage effects apply |
| [object_render_request_submit.cpp](object_render_request_submit.cpp) [.h](../../include/rendering/object_render_request_submit.h) | Submits visible model sections and keeps objective weapons visible through camouflage |
| [object_render_cache.cpp](object_render_cache.cpp) [.h](../../include/rendering/object_render_cache.h) | Keeps object lighting, colors and each player's model detail choices between frames |
| [object_drawing_state.h](../../include/rendering/object_drawing_state.h) | Records for object lighting, shader inputs and each player's model detail choices |
| [render_model_matrix_set.cpp](render_model_matrix_set.cpp) [.h](../../include/rendering/render_model_matrix_set.h) | Builds and orders node and blend matrices for each visible model region |
| [render_model_matrices.cpp](render_model_matrices.cpp) [.h](../../include/rendering/render_model_matrices.h) | Builds shader matrices that move vertices from the default pose to the current pose |
| [render_model_tag.h](../../include/rendering/render_model_tag.h) | Model tag records for skeletons, markers, geometry, detail levels, lighting and surface hits |
| [render_geometry.h](../../include/rendering/render_geometry.h) | Vertex streams, material parts, visibility bounds and node lists for models and levels |
| [placement_table.h](../../include/rendering/placement_table.h) | Geometry pages, visibility cells and drawing settings for repeated models, quads and triangles |
| [render_first_person_geometry.cpp](render_first_person_geometry.cpp) [.h](../../include/rendering/render_first_person_geometry.h) | Collects the geometry that a camera sees and draws first-person models |
| [first_person_model_request.cpp](first_person_model_request.cpp) [.h](../../include/rendering/first_person_model_request.h) | Asks the caches early for the geometry and textures of first-person models |

### Lights and shadows

| File | What it holds |
| --- | --- |
| [dynamic_lights.cpp](dynamic_lights.cpp) [.h](../../include/rendering/dynamic_lights.h) | Updates lights each tick and supplies projections, beams and flares for drawing |
| [light_datum.h](../../include/rendering/light_datum.h) | Records for live lights, their placement, shape, reach, color and animation |
| [render_light_setup.cpp](render_light_setup.cpp) [.h](../../include/rendering/render_light_setup.h) | Selects illuminated geometry, shadow casters and shaders and calculates screen projections |
| [light_projection_constants.cpp](light_projection_constants.cpp) [.h](../../include/rendering/light_projection_constants.h) | Computes the shader constants for a light's place, texture projection, fade and colors |
| [light_shadow_constants.cpp](light_shadow_constants.cpp) [.h](../../include/rendering/light_shadow_constants.h) | Chooses shadow map dimensions and sets the light's projection and depth for drawing |
| [shadow_light_definition.h](../../include/rendering/shadow_light_definition.h) | Shared light settings adjusted to fit each object casting a shadow |
| [shadow_light_frame.h](../../include/rendering/shadow_light_frame.h) | Shared light position, orientation and opacity records for drawing object shadows |
| [object_shadow_markers.h](../../include/rendering/object_shadow_markers.h) | Named markers and radii that focus detailed shadows during cutscenes |

### Lightmaps and the lighting of objects

| File | What it holds |
| --- | --- |
| [object_surface_lighting.cpp](object_surface_lighting.cpp) [.h](../../include/rendering/object_surface_lighting.h) | Samples nearby surfaces or the sky and builds the lights for an object |
| [object_lighting_cache.cpp](object_lighting_cache.cpp) [.h](../../include/rendering/object_lighting_cache.h) | Finds the light that an object is drawn with, and the unit through whose eyes a view is drawn |
| [object_lighting_update.cpp](object_lighting_update.cpp) [.h](../../include/rendering/object_lighting_update.h) | Uses screen size to schedule lighting samples and speed to blend them |
| [scripted_lighting.cpp](scripted_lighting.cpp) [.h](../../include/rendering/scripted_lighting.h) | Sets the two lights that a script gives to all objects with scripted lighting |
| [structures.cpp](structures.cpp) [.h](../../include/rendering/structures.h) | Finds triangles on levels and objects to sample baked lighting at collision points |
| [render_model_vertex_positions.cpp](render_model_vertex_positions.cpp) [.h](../../include/rendering/render_model_vertex_positions.h) | Reads the position and node of a model's vertex from plain and packed formats |
| [geometry_materials.cpp](geometry_materials.cpp) [.h](../../include/rendering/geometry_materials.h) | Checks which parts skip lightmaps and finds the texture used for surface lighting |
| [lightmap_object_lookup.cpp](lightmap_object_lookup.cpp) [.h](../../include/rendering/lightmap_object_lookup.h) | Finds baked lighting for scenery matching its placement and model |
| [lightmap_color_request.cpp](lightmap_color_request.cpp) [.h](../../include/rendering/lightmap_color_request.h) | Requests baked vertex colors for a cluster before they are needed |
| [lightmap_device_palettes.h](../../include/rendering/lightmap_device_palettes.h) | Device palettes for the current structure's lightmaps |
| [light_transfer_other_detail.h](../../include/rendering/light_transfer_other_detail.h) | With full detail in split screen, drops an object's cached light if another window shows a different level of detail (PC version only) |
| [animated_light_sample.h](../../include/rendering/animated_light_sample.h) | Color coefficients for the current animated lighting sample across the level structure |
| [spherical_harmonics.cpp](spherical_harmonics.cpp) [.h](../../include/rendering/spherical_harmonics.h) | Converts light direction and color into spherical harmonic coefficients |

### Fog

| File | What it holds |
| --- | --- |
| [fog_view_state.cpp](fog_view_state.cpp) [.h](../../include/rendering/fog_view_state.h) | Combines nearby and planar fog to set background color, sky visibility and viewing distance |
| [fog_cluster_blending.cpp](fog_cluster_blending.cpp) [.h](../../include/rendering/fog_cluster_blending.h) | Blends the fog of nearby clusters so that it changes smoothly as the viewer moves |
| [scenario_fog_clusters.cpp](scenario_fog_clusters.cpp) [.h](../../include/rendering/scenario_fog_clusters.h) | Follows openings within ten world units and records each cluster's shortest approach distance |
| [cluster_sky_fog.cpp](cluster_sky_fog.cpp) [.h](../../include/rendering/cluster_sky_fog.h) | Chooses which sky supplies fog and blends three layers by viewing direction |
| [fog_ramp_blending.cpp](fog_ramp_blending.cpp) [.h](../../include/rendering/fog_ramp_blending.h) | Uses changing weights to blend each cluster's base fog with linked fog settings |
| [fog_plane_lookup.cpp](fog_plane_lookup.cpp) [.h](../../include/rendering/fog_plane_lookup.h) | Finds the fog around the viewer, on one side of a plane or in a whole cluster |
| [fog_state.cpp](fog_state.cpp) [.h](../../include/rendering/fog_state.h) | Limits fog strength, blends layers by viewer depth and chooses how to draw them |
| [fog_sheets.cpp](fog_sheets.cpp) [.h](../../include/rendering/fog_sheets.h) | Blends and clips drifting fog against scene depth for immediate or later drawing |
| [fog_records.h](../../include/rendering/fog_records.h) | Records for fog layers, planes, drifting sheets, transitions and blending weights |
| [layered_fog.h](../../include/rendering/layered_fog.h) | Texture, motion, depth and blending settings for four layers of fog |
| [depth_ramp.h](../../include/rendering/depth_ramp.h) | Shader settings for fading fog sheets and weather layers with distance |

### Sky, water and lens flares

| File | What it holds |
| --- | --- |
| [scenario_skies.h](../../include/rendering/scenario_skies.h) | Sky and directional light records for lighting, lens flares, fog and brightness |
| [cluster_in_sky.cpp](cluster_in_sky.cpp) [.h](../../include/rendering/cluster_in_sky.h) | Checks whether a cluster belongs to the current view's sky |
| [render_sky_reflection.cpp](render_sky_reflection.cpp) [.h](../../include/rendering/render_sky_reflection.h) | `render_sky_reflection` makes an approximate mirror image of the sky. [`water_render`](render_queue.cpp) can use this texture for reflection and a screen copy from `water_capture_refraction` for refraction |
| [water_plane.h](../../include/rendering/water_plane.h) | Water surface mesh, shader, ripples, fog and depth fade settings |
| [visibility_slots.cpp](visibility_slots.cpp) [.h](../../include/rendering/visibility_slots.h) | Releases flare and water visibility tests and clears their pending results |
| [visibility_slot.h](../../include/rendering/visibility_slot.h) | Per-player lens flare and water visibility tests and pending pixel counts |
| [visibility_test_storage.h](../../include/rendering/visibility_test_storage.h) | Frame and player tracking for delayed flare and water visibility results |

### Shaders and materials

| File | What it holds |
| --- | --- |
| [shader_pass_parameters.cpp](shader_pass_parameters.cpp) [.h](../../include/rendering/shader_pass_parameters.h) | Combines material, scene and animation values for drawing and sets split-screen bounds |
| [shader_pass_records.h](../../include/rendering/shader_pass_records.h) | Material detail levels, shader variants, texture bindings, pixel operations and drawing states |
| [shader_pass_state.h](../../include/rendering/shader_pass_state.h) | Current material, shader pass, animated textures and inputs awaiting refresh |
| [shader_external_vector.cpp](shader_external_vector.cpp) [.h](../../include/rendering/shader_external_vector.h) | Supplies shaders with colors and directions from cameras, fog, lights, objects and HUD |
| [shader_input_state.h](../../include/rendering/shader_input_state.h) | Records for light projections, shadow settings, shader inputs and object fading patterns |
| [shader_cache.h](../../include/rendering/shader_cache.h) | Vertex program slots, requested and current input layouts, buffers and change flags |
| [shader_cache_block.h](../../include/rendering/shader_cache_block.h) | Reserves the block of memory in which the one cache of vertex programs is built |
| [vertex_inputs.h](../../include/rendering/vertex_inputs.h) | Vertex layouts, shader input types, register numbers and input lookup |
| [pixel_shader_words.h](../../include/rendering/pixel_shader_words.h) | Names the inputs and outputs of the stages that calculate a pixel's color |
| [packed_shader_alpha.h](../../include/rendering/packed_shader_alpha.h) | Converts opacity to the alpha byte used by shaders and render states |
| [render_globals_definition.h](../../include/rendering/render_globals_definition.h) | Map records for shared bitmaps, vertex shaders and the default material |

### Textures and bitmaps

| File | What it holds |
| --- | --- |
| [texture_cache_bitmaps.cpp](texture_cache_bitmaps.cpp) [.h](../../include/rendering/texture_cache_bitmaps.h) | Loads bitmap resolutions as needed, anticipates texture requests and lends unused cache memory |
| [texture_cache_update.h](../../include/rendering/texture_cache_update.h) | Frame updates for bitmap loading, texture resolution and borrowed cache memory |
| [xbox_texture_cache_update.cpp](xbox_texture_cache_update.cpp) [.h](../../include/rendering/xbox_texture_cache_update.h) | Advances the texture cache, loads predicted bitmaps and adjusts mipmap detail |
| [texture_cache_allocation_retry.h](../../include/rendering/texture_cache_allocation_retry.h) | Borrows memory from the texture cache and tries again for a limited time |
| [texture_cache_memory_source.cpp](texture_cache_memory_source.cpp) [.h](../../include/rendering/texture_cache_memory_source.h) | Borrows and returns texture cache memory for the voice mail menu |
| [texture_creation.cpp](texture_creation.cpp) [.h](../../include/rendering/texture_creation.h) | Creates flat, cube and volume textures, selects lightmap palettes and releases placeholder textures |
| [bitmap_texture_fetch.h](../../include/rendering/bitmap_texture_fetch.h) | Texture request flags, cache records and calls to fetch textures before drawing |
| [texture_stage_storage.h](../../include/rendering/texture_stage_storage.h) | Current and requested textures and the active color and depth surfaces |
| [texture_stage_dimensions.h](../../include/rendering/texture_stage_dimensions.h) | Pixel dimensions of the bitmap or render target at each texture stage |
| [sampler_state.h](../../include/rendering/sampler_state.h) | Makes a texture stage sample the nearest pixel and clamp at the edges |
| [default_palette.h](../../include/rendering/default_palette.h) | Default device palette for texture stages |
| [bitmap_sequences.h](../../include/rendering/bitmap_sequences.h) | Bitmap tag records for images, pixel formats, sprite frames and sequences |
| [bitmap_tag_lookups.cpp](bitmap_tag_lookups.cpp) [.h](../../include/rendering/bitmap_tag_lookups.h) | Finds the image for a bitmap index, animation frame or sprite |
| [bitmap_layout.cpp](bitmap_layout.cpp) [.h](../../include/rendering/bitmap_layout.h) | Packs texture formats, interleaves pixel coordinates and counts smaller image levels |
| [bitmap_pixels.cpp](bitmap_pixels.cpp) [.h](../../include/rendering/bitmap_pixels.h) | Allocates and releases bitmaps, locates pixels and samples colors at different detail levels |
| [s3tc.cpp](s3tc.cpp) [.h](../../include/rendering/s3tc.h) | Decodes pixel colors and transparency from DXT1, DXT3 and DXT5 textures |
| [compressed_block_color.cpp](compressed_block_color.cpp) [.h](../../include/rendering/compressed_block_color.h) | Expands packed RGB565 colors into eight bits per channel |

### The geometry cache

| File | What it holds |
| --- | --- |
| [geometry_cache_blocks.cpp](geometry_cache_blocks.cpp) [.h](../../include/rendering/geometry_cache_blocks.h) | Loads requested and predicted geometry from maps and frees unused blocks |
| [geometry_cache.h](../../include/rendering/geometry_cache.h) | Geometry block locations, loading options and a call to request cached geometry |
| [geometry_cache_memory.cpp](geometry_cache_memory.cpp) [.h](../../include/rendering/geometry_cache_memory.h) | Reserves the geometry cache, half a megabyte less for a solo campaign |
| [geometry_fixups.cpp](geometry_fixups.cpp) [.h](../../include/rendering/geometry_fixups.h) | Links loaded geometry and waits for drawing to finish before reusing vertex buffers |

### The graphics device and its targets

| File | What it holds |
| --- | --- |
| [render_device.cpp](render_device.cpp) [.h](../../include/rendering/render_device.h) | Sets up the device, binds shaders and textures, builds the queues and draws sprites, text and effects |
| [render_device_settings.h](../../include/rendering/render_device_settings.h) | Records for requested display options and active graphics device settings |
| [render_targets.cpp](render_targets.cpp) [.h](../../include/rendering/render_targets.h) | Creates, sizes and releases drawing surfaces for shadows, reflections and screen effects |
| [surface_resource_pairs.h](../../include/rendering/surface_resource_pairs.h) | Paired textures and drawing surfaces for lens flares, sights and shader effects |
| [render_pass_states.cpp](render_pass_states.cpp) [.h](../../include/rendering/render_pass_states.h) | Sets blending, shadow tests, texture sampling and material detail for drawing passes |
| [render_state_cache.h](../../include/rendering/render_state_cache.h) | Graphics device state numbers, settings and their cached values |
| [render_depth_state.h](../../include/rendering/render_depth_state.h) | Caches the depth comparison function and whether drawing writes to the depth buffer; the retail comparison build without `GAME_BUILD` uses separate variables for them |
| [push_buffer_reserve.cpp](push_buffer_reserve.cpp) [.h](../../include/rendering/push_buffer_reserve.h) | Reserves graphics command space after the device writes pending state changes |
| [device_push_words.h](../../include/rendering/device_push_words.h) | Names the commands that drawing code writes into the device's push buffer itself |
| [quad_vertex_copy.cpp](quad_vertex_copy.cpp) [.h](../../include/rendering/quad_vertex_copy.h) | Copies a screen rectangle's four vertices into the graphics command buffer |
| [sprite_strip.cpp](sprite_strip.cpp) [.h](../../include/rendering/sprite_strip.h) | Centers a sprite on a strip segment and scales its width by the segment's apparent length |

### Movies

| File | What it holds |
| --- | --- |
| [movie_player.cpp](movie_player.cpp) [.h](../../include/rendering/movie_player.h) | Decodes and displays movies with sound, controls frame timing and checks for skips |
| [bink_initialization.cpp](bink_initialization.cpp) [.h](../../include/rendering/bink_initialization.h) | Resets the movie player and connects the decoder to game memory allocation |
| [bink_frame_texture.cpp](bink_frame_texture.cpp) | Allocates the memory for a movie frame and fills in the header of its texture |
| [bink_frame_display.cpp](bink_frame_display.cpp) [.h](../../include/rendering/bink_frame_display.h) | Draws the current movie frame and calculates how much playback time remains |
