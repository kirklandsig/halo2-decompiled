// @flags /O2 /arch:SSE /Gr
#include "saved_frames_storage.h"
#include "timed_effect.h"
#include "projection_storage.h"
#include "view_context_storage.h"
/* RENDER_SINGLE_VIEWS.CPP: nested view setup and auxiliary rendering */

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

extern long g_4ba038;
extern dword g_4ba034, g_467014, g_467018;
extern point3f *g_468718;
struct s_display_setup
{
    byte flag;
    short_rect_pair rects;
};
extern s_display_setup g_unknown_485a88;
#define g_485a8a (g_unknown_485a88.rects)
extern char const *g_4e9bb8;
long g_4ba030;
long g_46701c = NONE;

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

/* Store each existing view fragment within its declared object. */
PRIVATE __forceinline void store_current_view(byte const *view)
{
    g_4b9da0 = *(point3f const *)view;
    g_4b9dac = *(vector3f const *)(view + 0xc);
    g_4b9db4 = *(real const *)(view + 0x14);
    g_4b9db8 = *(vector3f const *)(view + 0x18);
    g_4b9dc4 = *(dword const *)(view + 0x24);
    g_4b9dc8 = *(real const *)(view + 0x28);
    g_4b9dcc = *(real const *)(view + 0x2c);
    g_4b9dd0 = *(short const *)(view + 0x30);
    g_4b9dd2 = *(short const *)(view + 0x32);
    g_4b9dd4 = *(short const *)(view + 0x34);
    g_4b9dd6 = *(short const *)(view + 0x36);
    g_4b9dd8 = *(short_rectangle2d const *)(view + 0x38);
    g_4b9de0 = *(real const *)(view + 0x40);
    g_4b9de4 = *(real const *)(view + 0x44);
    memcpy(g_4b9de8, view + 0x48, 0x10);
    g_4b9df8 = *(dword const *)(view + 0x58);
    g_4b9dfc = *(real const *)(view + 0x5c);
    g_4b9e00 = *(real const *)(view + 0x60);
    g_4b9e04 = *(real const *)(view + 0x64);
    g_4b9e08 = *(real const *)(view + 0x68);
    g_4b9e0c = *(real const *)(view + 0x6c);
    g_4b9e10 = *(real const *)(view + 0x70);
}

PRIVATE __forceinline void store_current_projection(byte const *projection)
{
    g_4b9e14 = *(s_camera const *)projection;
    g_4b9e20 = *(real const *)(projection + 0xc);
    g_4b9e2c = *(real const *)(projection + 0x18);
    g_4b9e38 = *(real const *)(projection + 0x24);
    g_4b9e44 = *(real const *)(projection + 0x30);
    memcpy(g_4b9eb4, projection + 0xa0, sizeof(g_4b9eb4));
    g_4b9ecc = *(point2f const *)(projection + 0xb8);
    g_4b9ed0 = *(real const *)(projection + 0xbc);
}

// Draws the full-screen interface over the players' views: scene bars, split-screen lines and windows.
// @retail 0x2c790
void __stdcall render_interface_view(byte const *source)
{
    g_4b9ed4 = NONE;
    memcpy(&g_camera_storage, source + 0xc, sizeof(g_camera_storage));
    view_compute_projection_matrices((s_view_camera_fields const *)&g_camera_storage, 0, (byte *)&g_projection_storage);
    s_saved_frame_view frame;
    memset(&frame, 0, sizeof(frame));
    memcpy(frame.view, source + 0x80, sizeof(frame.view));
    view_compute_projection_matrices((s_view_camera_fields const *)frame.view, 0, frame.projection);
    frame.mode = 0;
    if (*(long const *)source == 1) frame.location = 0;
    else { frame.location = 1; frame.position = *g_468718; }
    long saved_index = ++g_46701c;
    frame.index = NONE;
    g_4850d0[saved_index] = frame;
    view_stack_activate_frame(&g_4850d0[saved_index]);
    /* retail stores the view's mode to the stack and never reads it back */
    long volatile unused_view_mode = *(long const *)source;
    cutscene_draw_overlay();
    split_screen_draw_dividers();
    window_manager_render(4, NONE, (c_render_window *)&g_4b9dd0);
    view_stack_pop();
}

typedef void (__stdcall *t_aux_view_callback)(void *context);

// Draws a whole frame of one color (black by default) and lets a callback draw on it.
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
    ++g_4ba034;
    frame_apply_parameters(&s_mode_parameters(2));
    s_saved_frame_view frame;
    memset(&frame, 0, sizeof(frame));
    frame.mode = 0;
    point3f const *source;
    if (!position) source = g_468718;
    else source = position;
    frame.position = *source;
    frame.location = 1;
    view_camera_from_placement((s_view_camera_fields *)frame.view, 0, 0, 0);
    memcpy(frame.view + 0x30, &g_485a8a, sizeof(g_485a8a));
    view_compute_projection_matrices((s_view_camera_fields const *)frame.view, 0, frame.projection);
    long saved_index = ++g_46701c;
    g_camera_storage = *(s_camera_storage const *)frame.view;
    g_4850d0[saved_index] = frame;
    view_stack_activate_frame(&g_4850d0[saved_index]);
    if (callback) callback(context);
    view_stack_pop();
    render_device_unbind_resources();
}

// Draws a whole frame that holds only the interface, with the movie behind it when one plays.
// @retail 0x2c8a0 standard
void __stdcall render_interface_frame(byte const *source)
{
    s_render_frame_parameters parameters;
    g_4ba030 = 1;
    ++g_4ba034;
    memset(&parameters, 0, sizeof(parameters));
    parameters.mode = 1;
    frame_apply_parameters(&parameters);
    s_saved_frame_view frame;
    memset(&frame, 0, sizeof(frame));
    memcpy(&g_camera_storage, source + 0xc, sizeof(g_camera_storage));
    view_compute_projection_matrices((s_view_camera_fields const *)&g_camera_storage, 0, (byte *)&g_projection_storage);
    memcpy(frame.view, source + 0x80, sizeof(frame.view));
    view_compute_projection_matrices((s_view_camera_fields const *)frame.view, 0, frame.projection);
    frame.position = *g_468718;
    frame.mode = 0;
    frame.location = 1;
    long saved_index = ++g_46701c;
    g_4850d0[saved_index] = frame;
    view_stack_activate_frame(&g_4850d0[saved_index]);
    if (g_4e9194) bink_playback_present_frame();
    *(long *)g_54d598.unknown00 = NONE;
    window_manager_render(4, NONE, (c_render_window *)(source + 0xb0));
    if (g_4e9bb8)
    {
        long location = map_location_get(g_4e9bb8);
        if (location != 3 && location != 4) cache_copy_progress_for_map(g_4e9bb8);
    }
    view_stack_pop();
    render_device_unbind_resources();
    g_4ba030 = 0;
}

// Draws the scene from a given camera into a rectangle of the screen, for models shown in the interface.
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
    /* the two clip distances are reals: read them as such (retail copies them with movss) */
    *(real *)(frame.view + 0x40) = *(real const *)&g_467014;
    *(real *)(frame.view + 0x44) = *(real const *)&g_467018;
    *(real *)(frame.view + 0x28) = angle;
    *(real *)(frame.view + 0x2c) = 1.0f;
    *(short *)(frame.view + 0x32) = left;
    *(short *)(frame.view + 0x30) = top;
    *(short *)(frame.view + 0x36) = right;
    *(short *)(frame.view + 0x34) = bottom;
    memcpy(frame.view + 0x38, frame.view + 0x30, sizeof(short_rectangle2d));
    frame.view[0x58] = false; frame.view[0x68] = false;
    *(long *)(frame.unknown26c + 0x24) = 0;
    frame.index = NONE; frame.mode = 0; frame.flag06 = false; frame.location = 0;
    memset(frame.records, 0, sizeof(frame.records));
    *(long *)(frame.unknown26c + 4) = 0;
    *(long *)(frame.unknown26c + 0x1c) = 0;
    frame.unknown26c[0x28] = false;
    real clip[4];
    render_camera_get_clip_bounds((s_render_camera_viewport const *)frame.view, clip);
    view_compute_projection_matrices((s_view_camera_fields const *)frame.view, (box2f const *)clip, frame.projection);
    g_4ba019 = true;
    ++g_4ba038;
    g_4b9ed4 = frame.index;
    g_4b9ee4 = 0; g_4b9ee0 = 0; g_4b9ee8 = false;
    g_4b9ed8 = NONE; g_4b9edc = NONE; g_4b9eec = NONE; g_4b9ee9 = false;
    memcpy(g_view_context_storage.frame_records, frame.records, sizeof(frame.records));
    g_4ba010 = true;
    memcpy(&g_camera_storage, frame.view, sizeof(g_camera_storage));
    view_compute_projection_matrices((s_view_camera_fields const *)&g_camera_storage, (box2f const *)clip, (byte *)&g_projection_storage);
    first_person_render_models_update(); sky_model_build_nodes(); lights_update_distance_fades();
    long saved_index = ++g_46701c;
    g_4850d0[saved_index] = frame;
    view_stack_activate_frame(&g_4850d0[saved_index]);
    render_view_passes(2, 1, false, 0, 0, 0, 0.0f);
    view_stack_pop();
    g_4ba010 = false;
}

s_render_view_storage g_render_view_storage;

s_saved_frames_storage g_saved_frames_storage;
