// @flags /O2 /arch:SSE /Gr
/* While a map loads without a movie, the game draws the progress text on a dark blue background.
   Each frame also keeps the network session running. */

#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include "loading_progress_frame.h"
#include "link_endpoints_and_routes.h"
#include "network_frame.h"
#include "main_frame_timing.h"
#include "render_device.h"
#include "link_connection.h"
#include "loading_progress_text.h"

typedef void (__stdcall *t_aux_view_callback)(void *context);
void render_frame_with_callback(point3f const *clear_color, t_aux_view_callback callback, void *context);

static __forceinline void draw_progress_frame(point3f const *color, real progress)
{
	render_frame_with_callback(color, (t_aux_view_callback)loading_progress_on_frame_draw, &progress);
}

/* Updates the network and draws one frame of the map copy progress screen.
   All packets received in this frame share one timestamp. The callback gets the reported copy progress. */
// @retail 0x12b6f0
void loading_progress_frame_draw(real progress)
{
	if (g_network_subsystems_running)
	{
		g_network_time_is_fixed = true;
		g_network_time_fixed_value = GetTickCount();
		network_link_receive(g_network_packet_transport);
		g_network_time_is_fixed = false;
		g_network_time_fixed_value = GetTickCount();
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
