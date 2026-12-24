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

struct s_camera_placement;
struct s_view_grid_size;
struct s_view_camera_fields;
struct s_render_camera_viewport;

struct short_rect { short v0, v1, v2, v3; };
struct short_rect_pair { short_rect a, b; };

extern long g_render_world_view_count;
extern dword g_render_frame_number, g_render_default_near_clip, g_render_default_far_clip;
extern point3f *g_color_rgb_black;
struct s_display_setup
{
    byte flag;
    short_rect_pair screen_rectangles;
};
extern s_display_setup g_render_display_setup;
extern char const *g_loading_awaited_map_name;
long g_render_active_frame_mode;
long g_render_view_stack_top = NONE;

void view_compute_projection_matrices(s_view_camera_fields const *view, box2f const *clip, byte *out);
bool render_camera_get_clip_bounds(s_render_camera_viewport const *view, real *out);
void view_camera_from_placement(s_view_camera_fields *view, s_camera_placement const *source, s_view_grid_size const *first, s_view_grid_size const *second);
void frame_apply_parameters(s_render_frame_parameters const *parameters);
void __stdcall view_stack_activate_frame(s_saved_frame_view const *frame);
void view_stack_pop(void);
void render_device_unbind_resources(void);
void cutscene_draw_overlay(void);
void split_screen_draw_dividers(void);
void window_manager_render(long index, long fallback_index, c_render_window *window);
void bink_playback_present_frame(void);
long map_location_get(char const *map_name);
real cache_copy_progress_for_map(char const *map_name);
void location_find_for_position(s_location *location, point3f const *point);
void first_person_render_models_update(void);
void sky_model_build_nodes(void);
void lights_update_distance_fades(void);
void __stdcall render_view_passes(long first, bool second, bool enabled, bool fourth,
    long fifth, long sixth, real value);

/* Copies a camera into the current view, field by field. Nothing calls it. */
PRIVATE __forceinline void store_current_view(byte const *view)
{
    g_render_view_storage.camera.position = *(point3f const *)view;
    g_render_view_storage.camera.forward = *(vector3f const *)(view + 0xc);
    g_render_view_storage.camera.forward.k = *(real const *)(view + 0x14);
    g_render_view_storage.camera.up = *(vector3f const *)(view + 0x18);
    g_render_view_storage.camera.field_24 = *(dword const *)(view + 0x24);
    g_render_view_storage.camera.angle = *(real const *)(view + 0x28);
    g_render_view_storage.camera.scale = *(real const *)(view + 0x2c);
    g_render_view_storage.camera.top = *(short const *)(view + 0x30);
    g_render_view_storage.camera.left = *(short const *)(view + 0x32);
    g_render_view_storage.camera.bottom = *(short const *)(view + 0x34);
    g_render_view_storage.camera.right = *(short const *)(view + 0x36);
    g_render_view_storage.camera.outer = *(short_rectangle2d const *)(view + 0x38);
    g_render_view_storage.camera.near_distance = *(real const *)(view + 0x40);
    g_render_view_storage.camera.far_distance = *(real const *)(view + 0x44);
    memcpy(g_render_view_storage.camera.near_clip_plane, view + 0x48, 0x10);
    g_render_view_storage.camera.has_crop = *(dword const *)(view + 0x58);
    g_render_view_storage.camera.center_x = *(real const *)(view + 0x5c);
    g_render_view_storage.camera.center_y = *(real const *)(view + 0x60);
    g_render_view_storage.camera.crop_scale = *(real const *)(view + 0x64);
    g_render_view_storage.camera.has_offset = *(real const *)(view + 0x68);
    g_render_view_storage.camera.offset_x = *(real const *)(view + 0x6c);
    g_render_view_storage.camera.offset_y = *(real const *)(view + 0x70);
}

/* Copies a projection into the current view. Nothing calls it. */
PRIVATE __forceinline void store_current_projection(byte const *projection)
{
    g_render_view_storage.projection.camera = *(s_camera const *)projection;
    g_render_view_storage.projection.camera.right.k = *(real const *)(projection + 0xc);
    g_render_view_storage.projection.camera.up.k = *(real const *)(projection + 0x18);
    g_render_view_storage.projection.camera.forward.k = *(real const *)(projection + 0x24);
    g_render_view_storage.projection.camera.position.z = *(real const *)(projection + 0x30);
    memcpy(g_render_view_storage.projection.field_a0, projection + 0xa0, sizeof(g_render_view_storage.projection.field_a0));
    g_render_view_storage.projection.scale = *(point2f const *)(projection + 0xb8);
    g_render_view_storage.projection.scale.y = *(real const *)(projection + 0xbc);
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
    if (*(long const *)source == 1) frame.location = 0;
    else { frame.location = 1; frame.position = *g_color_rgb_black; }
    long saved_index = ++g_render_view_stack_top;
    frame.index = NONE;
    g_saved_frames_storage.frames[saved_index] = frame;
    view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
    /* Written this way to match the original's code. */
    long volatile unused_view_mode = *(long const *)source;
    cutscene_draw_overlay();
    split_screen_draw_dividers();
    window_manager_render(4, NONE, (c_render_window *)&g_render_view_storage.camera.top);
    view_stack_pop();
}

typedef void (__stdcall *t_aux_view_callback)(void *context);

// Draws a whole frame of one color and lets a callback draw on it. The color comes in position, as red, green
// and blue in x, y and z; without one the frame is black.
// @retail 0x2ca00
void render_frame_with_callback(point3f const *position, t_aux_view_callback callback, void *context)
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
    if (!position) source = g_color_rgb_black;
    else source = position;
    frame.position = *source;
    frame.location = 1;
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
    frame.position = *g_color_rgb_black;
    frame.mode = 0;
    frame.location = 1;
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

// Draws the scene from a given camera into a rectangle of the screen, for models shown in the interface. The
// names of two parameters are crossed: up is the direction in which the camera looks, forward is what is up
// for it. angle is the field of view.
// @retail 0x2c560
void render_scene_in_rectangle(short left, short top, short right, short bottom,
    vector3f const *up, real angle, vector3f const *forward, point3f const *position)
{
    s_location location;
    location_find_for_position(&location, position);
    s_saved_frame_view frame;
    *(vector3f *)(frame.view + 0x18) = *forward;
    *(vector3f *)(frame.view + 0xc) = *up;
    *(point3f *)frame.view = *position;
    frame.view[0x24] = false;
    /* The two clip distances hold reals, though they are declared as dwords. */
    *(real *)(frame.view + 0x40) = *(real const *)&g_render_default_near_clip;
    *(real *)(frame.view + 0x44) = *(real const *)&g_render_default_far_clip;
    *(real *)(frame.view + 0x28) = angle;
    *(real *)(frame.view + 0x2c) = 1.0f;
    *(short *)(frame.view + 0x32) = left;
    *(short *)(frame.view + 0x30) = top;
    *(short *)(frame.view + 0x36) = right;
    *(short *)(frame.view + 0x34) = bottom;
    memcpy(frame.view + 0x38, frame.view + 0x30, sizeof(short_rectangle2d));
    frame.view[0x58] = false; frame.view[0x68] = false;
    *(long *)(frame.view_effects + 0x24) = 0;
    frame.index = NONE; frame.mode = 0; frame.flag06 = false; frame.location = 0;
    memset(frame.records, 0, sizeof(frame.records));
    *(long *)(frame.view_effects + 4) = 0;
    *(long *)(frame.view_effects + 0x1c) = 0;
    frame.view_effects[0x28] = false;
#if GAME_BUILD
    /* nobody sets these two. The first says that the view has fog of its own, which is the empty record above: none. The
       console's stack was not 0 there at any look, so a model of the menus is drawn clear; with 0 it keeps the fog of the
       view drawn before it. The second only adds a clear of a helper picture: there it was on for a page's first model */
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
    g_render_view_storage.view_context.local_user = NONE; g_render_view_storage.view_context.object_index = NONE; g_render_view_storage.view_context.sky_index = NONE; g_render_view_storage.view_context.kind = false;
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
