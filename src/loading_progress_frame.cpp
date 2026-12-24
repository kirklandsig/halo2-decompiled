// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>

class c_packet_link;
void network_link_receive(c_packet_link *link);
void network_update_services(void);
void network_send_frame_updates(void);
void main_time_wait_for_vblank(void);
void back_buffer_swap(long a, long b);
extern bool g_4d8ba0;
extern c_packet_link *g_510560;

typedef void (__stdcall *t_aux_view_callback)(void *context);
void render_frame_with_callback(point3f const *position, t_aux_view_callback callback, void *context);
void __stdcall loading_progress_on_frame_draw(real const *arg_0);

static __forceinline void draw_progress_frame(point3f const *color, real progress)
{
    render_frame_with_callback(color, (t_aux_view_callback)loading_progress_on_frame_draw, &progress);
}

/* keeps the network and the screen alive while showing a progress value */
// @retail 0x12b6f0
void loading_progress_frame_draw(real progress)
{
    if (g_4d8ba0)
    {
        g_510548 = 1;
        g_51054c = GetTickCount();
        network_link_receive(g_510560);
        g_510548 = 0;
        g_51054c = GetTickCount();
    }
    network_update_services();
    network_send_frame_updates();
    point3f color;
    color.x = 12.0f / 255.0f;
    color.y = 17.0f / 255.0f;
    color.z = 32.0f / 255.0f;
    draw_progress_frame(&color, progress);
    main_time_wait_for_vblank();
    back_buffer_swap(0, 0);
}
