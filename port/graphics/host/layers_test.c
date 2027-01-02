/* Exercise the depth check on the first eligible draw without a driver.
   From the root on 64-bit Linux,
   clang -std=gnu99 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
       -Iport/platform -Wno-ignored-attributes \
       port/graphics/host/layers_test.c -o build/layers_test && build/layers_test */
#include "../graphics_pixel.c"
#include "../graphics_triangles_internal.h"   /* PORT_DEPTH_WINDOW_Z */

#define TEST_NAME "layers"
#include "host_test.h"

struct port_graphics_state port_graphics;
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];
int port_pixel_ahead;
static int need, reads, bad_read, missing_base, discard, counting, transient, on = 1;

unsigned long port_visibility_serial(void) { return counting; }
static int device_on(void) { return on; }

/* Simulate both depth tests missing 16 pixels while steps is below need.
   Return the sum of the two miss counts, or -1 for a failed read or incomplete
   base coverage. The control (negative steps) bypasses the depth comparison
   but still loses those pixels on a discard. */
static int misses(int steps, int *equal, int *less_equal)
{
	if (++reads == bad_read || missing_base)
		return -1;
	*equal = *less_equal = discard || (steps >= 0 && steps < need) ? 16 : 0;
	if (transient)
		need = 0;
	return *equal + *less_equal;
}

static int chosen(int behind)
{
	struct port_pixel_state state = { .depth = D3DZB_USEW, .depth_function = D3DCMP_EQUAL };
	need = behind;
	port_pixel_begin_layer(&state);
	if (state.depth_offset)
		return state.depth_function == D3DCMP_LESSEQUAL ? -(int)state.depth_offset_units : -1;
	return state.depth_function == D3DCMP_EQUAL ? 0 : -1;
}

static void test_when_measurement_runs(void)
{
	port_pixel_layers_device(device_on, NULL);
	test_check("a device without the check gets no offset", chosen(3) == 0 && !reads);
	port_pixel_layers_device(device_on, misses);
	port_pixel_ahead = 1;
	test_check("no draw while preparing shapes", chosen(3) == 0 && !reads);
	port_pixel_ahead = 0;
	counting = 1;
	port_pixel_layers_prepare();
	test_check("no draw during a visibility count", chosen(3) == 0 && !reads);
	counting = 0;

	static DWORD holes[32];
	port_graphics.stipple = holes;
	D3D__RenderState[D3DRS_STIPPLEENABLE] = 1;
	port_pixel_layers_prepare();
	test_check("no draw through a stipple pattern", chosen(3) == 0 && !reads);
	memset(holes, 0xff, sizeof(holes));
	float const previous = port_pixel_layers_nearer_choose(0);
	port_pixel_layers_prepare();
	test_check("an explicit setting skips the level check", !reads);
	port_pixel_layers_nearer_choose(previous);
	test_check("a clean comparison keeps strict equality", chosen(0) == 0 && reads == 1);
	test_check("only one check on that device", chosen(3) == 0 && reads == 1);
}

/* Check which draws take the replacement device's three-step offset. */
static void test_which_layers_move(void)
{
	port_pixel_layers_device(device_on, misses);
	test_check("a replacement gets the smallest passing offset", chosen(3) == 3);

	struct port_pixel_state state = { .depth = D3DZB_USEW, .depth_function = D3DCMP_LESSEQUAL, .writes_depth = 1 };
	port_pixel_begin_layer(&state);
	test_check("leave the depth writer in place", !state.depth_offset);
	state.writes_depth = 0;
	state.depth_offset = 1;
	state.depth_offset_units = -17;
	port_pixel_begin_layer(&state);
	test_check("keep the game's own offset", state.depth_offset_units == -17);
	state.depth_offset = 0;
	state.depth_function = D3DCMP_GREATER;
	port_pixel_begin_layer(&state);
	test_check("a strict comparison stays strict", !state.depth_offset && state.depth_function == D3DCMP_GREATER);
	state.depth_function = D3DCMP_LESSEQUAL;
	state.depth = PORT_DEPTH_WINDOW_Z;
	port_pixel_begin_layer(&state);
	test_check("leave window z alone", !state.depth_offset);
	state.depth = D3DZB_USEW;
	port_pixel_begin_layer(&state);
	test_check("move a read-only less-or-equal layer", state.depth_offset && state.depth_offset_units == -3);
	D3D__RenderState[D3DRS_ZBIAS] = 1;
	test_check("no second bias on moved corners", chosen(3) == 0);
	D3D__RenderState[D3DRS_ZBIAS] = 0;
	on = 0;
	test_check("a lost card leaves software alone", chosen(3) == 0);
	on = 1;
}

static void test_measurement_limits(void)
{
	port_pixel_layers_device(device_on, misses);
	test_check("one step suffices", chosen(1) == 1);
	port_pixel_layers_device(device_on, misses);
	test_check("the upper limit itself can pass", chosen(PORT_LAYER_LIMIT) == PORT_LAYER_LIMIT);
	port_pixel_layers_device(device_on, misses);
	test_check("never extrapolate beyond the limit", chosen(PORT_LAYER_LIMIT + 1) == 0);
}

static void test_inconclusive_measurements(void)
{
	port_pixel_layers_device(device_on, misses);
	missing_base = 1;
	test_check("missing coverage is inconclusive", chosen(1) == 0);
	missing_base = 0;
	port_pixel_layers_device(device_on, misses);
	discard = 1;
	test_check("an unconditional discard gets no bias", chosen(1) == 0);
	discard = 0;

	/* port_layer_measure tries zero, the control, zero again and the limit before searching. */
	enum { READS_THROUGH_REPEAT = 3, FIRST_SEARCH_READ = 5 };
	port_pixel_layers_device(device_on, misses);
	bad_read = reads + FIRST_SEARCH_READ;
	test_check("failed read during search keeps zero", chosen(3) == 0 && reads == bad_read);

	port_pixel_layers_device(device_on, misses);
	int const before_repeat = reads;
	transient = 1;
	test_check("a miss that does not repeat gets no offset",
		chosen(3) == 0 && reads == before_repeat + READS_THROUGH_REPEAT);
	transient = 0;
}

/* Check the minimum offset for cards whose misses come and go. */
static void test_minimum_offset(void)
{
	port_pixel_layers_device(device_on, misses);
	port_pixel_layers_least(1);
	int const before = reads;
	port_pixel_layers_prepare();
	test_check("a known minimum leaves the check for the first draw", reads == before);
	port_pixel_ahead = 1;
	test_check("the least counts for shapes made ahead of the check", chosen(0) == 1);
	port_pixel_ahead = 0;
	test_check("a clean check keeps the least", chosen(0) == 1);
	D3D__RenderState[D3DRS_ZBIAS] = 1;
	test_check("nor does the least move corners twice", chosen(0) == 0);
	D3D__RenderState[D3DRS_ZBIAS] = 0;
	port_pixel_layers_device(device_on, misses);
	test_check("the check can ask for more than the least", chosen(3) == 3);
	port_pixel_layers_device(device_on, misses);
	missing_base = 1;
	test_check("an inconclusive check keeps the least", chosen(3) == 1);
	missing_base = 0;
	on = 0;
	test_check("a lost card leaves software alone with a least too", chosen(3) == 0);
	on = 1;

	port_pixel_layers_device(device_on, misses);
	int const before_zero = reads;
	port_pixel_layers_nearer_choose(0);
	test_check("explicit zero disables the check and the least", chosen(3) == 0 && reads == before_zero);
}

int main(void)
{
	unsetenv("HALO2_PORT_LAYERS_NEARER");
	test_when_measurement_runs();
	test_which_layers_move();
	test_measurement_limits();
	test_inconclusive_measurements();
	test_minimum_offset();
	return test_done();
}
