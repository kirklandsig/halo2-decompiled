// @flags /O2 /arch:SSE /Gr
/* Draws what is not a player's view of the world: the interface that covers the whole screen, frames that
   hold only the interface or a single color, and the scenes with models that menus show in a rectangle.
   Each pushes a view on the view stack, draws and pops it again. */

#include "saved_frames_storage.h"
#include "timed_effect.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "render_view_records.h"
#include "window_channels.h"
#include "object_queries.h"
#include <string.h>

#include "render_single_views.h"
#include "render_visibility_lists.h"
#include "shader_pass_parameters.h"
#include "loading.h"
#include "view_projection_and_weather.h"
#include "render_device.h"
#include "cutscene_draw.h"
#include "interface_quads.h"
#include "window_manager.h"
#include "movie_player.h"
#include "cache_copy_requests.h"
#include "map_transfer_status.h"
#include "structure_location.h"
#include "object_lighting_cache.h"
#include "render_lights_shadows_sky.h"
#include "dynamic_lights.h"
#include "record_pool.h"

struct s_camera_placement;
struct s_view_grid_size;
struct s_view_camera_fields;
struct s_render_camera_viewport;


struct s_screen_rectangles { short_rectangle2d display, safe_area; };

extern dword g_render_frame_number, g_render_default_near_clip, g_render_default_far_clip;
struct s_display_setup
{
    byte flag;
    s_screen_rectangles screen_rectangles;
};
long g_render_active_frame_mode;
long g_render_view_stack_top = NONE;

/* Copies a camera into the current view, field by field. Nothing calls it. */
PRIVATE __forceinline void store_current_view(s_camera_storage const *view)
{
    g_render_view_storage.camera.position = view->position;
    g_render_view_storage.camera.forward = view->forward;
    g_render_view_storage.camera.forward.k = view->forward.k;
    g_render_view_storage.camera.up = view->up;
    g_render_view_storage.camera.field_24 = view->field_24;
    g_render_view_storage.camera.angle = view->angle;
    g_render_view_storage.camera.scale = view->scale;
    g_render_view_storage.camera.top = view->top;
    g_render_view_storage.camera.left = view->left;
    g_render_view_storage.camera.bottom = view->bottom;
    g_render_view_storage.camera.right = view->right;
    g_render_view_storage.camera.outer = view->outer;
    g_render_view_storage.camera.near_distance = view->near_distance;
    g_render_view_storage.camera.far_distance = view->far_distance;
    memcpy(g_render_view_storage.camera.near_clip_plane, view->near_clip_plane, 0x10);
    g_render_view_storage.camera.has_crop = view->has_crop;
    g_render_view_storage.camera.center_x = view->center_x;
    g_render_view_storage.camera.center_y = view->center_y;
    g_render_view_storage.camera.crop_scale = view->crop_scale;
    g_render_view_storage.camera.has_offset = view->has_offset;
    g_render_view_storage.camera.offset_x = view->offset_x;
    g_render_view_storage.camera.offset_y = view->offset_y;
}

/* Copies a projection into the current view. Nothing calls it. */
PRIVATE __forceinline void store_current_projection(s_projection_storage const *projection)
{
    g_render_view_storage.projection.camera = projection->camera;
    g_render_view_storage.projection.camera.right.k = projection->camera.right.k;
    g_render_view_storage.projection.camera.up.k = projection->camera.up.k;
    g_render_view_storage.projection.camera.forward.k = projection->camera.forward.k;
    g_render_view_storage.projection.camera.position.z = projection->camera.position.z;
    memcpy(g_render_view_storage.projection.field_a0, projection->field_a0, sizeof(g_render_view_storage.projection.field_a0));
    g_render_view_storage.projection.scale = projection->scale;
    g_render_view_storage.projection.scale.y = projection->scale.y;
}

// Draws the interface that covers the whole screen over the players' views: the cutscene overlay, the lines
// between split screens and the windows. The source holds its mode, a camera at 0x0c and the camera of the
// frame at 0x80. Only in mode 1 is the screen not cleared to black first.
// @retail 0x2c790
void __stdcall render_interface_view(byte const *source)
{
    g_render_view_storage.view_context.player_index = NONE;
    memcpy(&g_render_view_storage.camera, source + 0xc, sizeof(g_render_view_storage.camera));
    view_compute_projection_matrices((s_view_camera_fields const *)&g_render_view_storage.camera, 0, (byte *)&g_render_view_storage.projection);
    s_saved_frame_view frame;
    memset(&frame, 0, sizeof(frame));
    memcpy(frame.view, source + 0x80, sizeof(frame.view));
    view_compute_projection_matrices((s_view_camera_fields const *)frame.view, 0, frame.projection);
    frame.mode = 0;
    if (*(long const *)source == 1) frame.clears_target = 0;
    else { frame.clears_target = 1; frame.clear_color = *g_color_rgb_black; }
    long saved_index = ++g_render_view_stack_top;
    frame.index = NONE;
    g_saved_frames_storage.frames[saved_index] = frame;
    view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
    long volatile unused_view_mode = *(long const *)source;
    cutscene_draw_overlay();
    split_screen_draw_dividers();
    window_manager_render(4, NONE, (c_render_window *)&g_render_view_storage.camera.top);
    view_stack_pop();
}

typedef void (__stdcall *t_aux_view_callback)(void *context);

// Clears the frame to the supplied color or black before calling the optional drawing function.
// @retail 0x2ca00
void render_frame_with_callback(point3f const *clear_color, t_aux_view_callback callback, void *context)
{
    struct s_mode_parameters : s_render_frame_parameters
    {
        s_mode_parameters(long frame_mode)
        {
            memset(this, 0, sizeof(*this));
            mode = frame_mode;
        }
    };
    ++g_render_frame_number;
    frame_apply_parameters(&s_mode_parameters(2));
    s_saved_frame_view frame;
    memset(&frame, 0, sizeof(frame));
    frame.mode = 0;
    point3f const *source;
    if (!clear_color) source = g_color_rgb_black;
    else source = clear_color;
    frame.clear_color = *source;
    frame.clears_target = 1;
    view_camera_from_placement((s_view_camera_fields *)frame.view, 0, 0, 0);
    memcpy(frame.view + 0x30, &g_render_display_setup.screen_rectangles, sizeof(g_render_display_setup.screen_rectangles));
    view_compute_projection_matrices((s_view_camera_fields const *)frame.view, 0, frame.projection);
    long saved_index = ++g_render_view_stack_top;
    g_render_view_storage.camera = *(s_camera_storage const *)frame.view;
    g_saved_frames_storage.frames[saved_index] = frame;
    view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
    if (callback) callback(context);
    view_stack_pop();
    render_device_unbind_resources();
}

// Draws a whole frame that holds only the interface, with the movie behind it when one plays. The source is
// laid out as for render_interface_view.
// @retail 0x2c8a0 standard
void __stdcall render_interface_frame(byte const *source)
{
    s_render_frame_parameters parameters;
    g_render_active_frame_mode = 1;
    ++g_render_frame_number;
    memset(&parameters, 0, sizeof(parameters));
    parameters.mode = 1;
    frame_apply_parameters(&parameters);
    s_saved_frame_view frame;
    memset(&frame, 0, sizeof(frame));
    memcpy(&g_render_view_storage.camera, source + 0xc, sizeof(g_render_view_storage.camera));
    view_compute_projection_matrices((s_view_camera_fields const *)&g_render_view_storage.camera, 0, (byte *)&g_render_view_storage.projection);
    memcpy(frame.view, source + 0x80, sizeof(frame.view));
    view_compute_projection_matrices((s_view_camera_fields const *)frame.view, 0, frame.projection);
    frame.clear_color = *g_color_rgb_black;
    frame.mode = 0;
    frame.clears_target = 1;
    long saved_index = ++g_render_view_stack_top;
    g_saved_frames_storage.frames[saved_index] = frame;
    view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
    if (g_movie_player_state.movie) bink_playback_present_frame();
    *(long *)g_window_manager.render_window_index = NONE;
    window_manager_render(4, NONE, (c_render_window *)(source + 0xb0));
    if (g_loading_awaited_map_name)
    {
        long location = map_location_get(g_loading_awaited_map_name);
        if (location != 3 && location != 4) cache_copy_progress_for_map(g_loading_awaited_map_name);
    }
    view_stack_pop();
    render_device_unbind_resources();
    g_render_active_frame_mode = 0;
}

// Draws an interface model in a screen rectangle using the supplied camera and field of view.
// @retail 0x2c560
void render_scene_in_rectangle(short left, short top, short right, short bottom,
    vector3f const *forward, real angle, vector3f const *up, point3f const *position)
{
    s_location location;
    location_find_for_position(&location, position);
    s_saved_frame_view frame;
    s_camera_storage *camera = (s_camera_storage *)frame.view;
    camera->up = *up;
    camera->forward = *forward;
    camera->position = *position;
    frame.view[0x24] = false;
    /* The two clip distances hold reals, though they are declared as dwords. */
    camera->near_distance = *(real const *)&g_render_default_near_clip;
    camera->far_distance = *(real const *)&g_render_default_far_clip;
    camera->angle = angle;
    camera->scale = 1.0f;
    camera->left = left;
    camera->top = top;
    camera->right = right;
    camera->bottom = bottom;
    memcpy(&camera->outer, &camera->top, sizeof(short_rectangle2d));
    frame.view[0x58] = false; frame.view[0x68] = false;
    *(long *)(frame.view_effects + 0x24) = 0;
    frame.index = NONE; frame.mode = 0; frame.flag06 = false; frame.clears_target = 0;
    memset(frame.records, 0, sizeof(frame.records));
    *(long *)(frame.view_effects + 4) = 0;
    *(long *)(frame.view_effects + 0x1c) = 0;
    frame.view_effects[0x28] = false;
#if GAME_BUILD
    /* The console leaves both fields unset. The fog flag reads as true, so the empty records clear
       the previous view's fog. The PC sets it explicitly and disables scaling. On the console the
       first model on a page can also trigger a full-screen clear through the scaling flag. */
    frame.view_effects[0] = true;
    frame.scaled = false;
#endif
    real clip[4];
    render_camera_get_clip_bounds((s_render_camera_viewport const *)frame.view, clip);
    view_compute_projection_matrices((s_view_camera_fields const *)frame.view, (box2f const *)clip, frame.projection);
    g_render_view_storage.uses_detail_override = true;
    ++g_render_world_view_count;
    g_render_view_storage.view_context.player_index = frame.index;
    g_render_view_storage.view_context.cluster = 0; g_render_view_storage.view_context.leaf = 0; g_render_view_storage.view_context.invalid = false;
    g_render_view_storage.view_context.local_user = NONE; g_render_view_storage.view_context.controller_index = NONE; g_render_view_storage.view_context.sky_index = NONE; g_render_view_storage.view_context.kind = false;
    memcpy(g_render_view_storage.view_context.frame_records, frame.records, sizeof(frame.records));
    g_render_view_storage.is_interface_scene = true;
    memcpy(&g_render_view_storage.camera, frame.view, sizeof(g_render_view_storage.camera));
    view_compute_projection_matrices((s_view_camera_fields const *)&g_render_view_storage.camera, (box2f const *)clip, (byte *)&g_render_view_storage.projection);
    first_person_render_models_update(); sky_model_build_nodes(); lights_update_distance_fades();
    long saved_index = ++g_render_view_stack_top;
    g_saved_frames_storage.frames[saved_index] = frame;
    view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
    render_view_passes(2, 1, false, 0, 0, 0, 0.0f);
    view_stack_pop();
    g_render_view_storage.is_interface_scene = false;
}

s_render_view_storage g_render_view_storage;

s_saved_frames_storage g_saved_frames_storage;
