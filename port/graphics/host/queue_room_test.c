/* A host test of the ring with a reader that runs only when told, and of a clear
   whose comparison cannot get memory.
   clang --target=x86_64-linux-gnu -O2 -Wno-psabi -ffunction-sections -fdata-sections -Wl,--gc-sections -Iport/platform -Wno-ignored-attributes \
       -fms-extensions port/graphics/host/queue_room_test.c port/graphics/graphics_formats.c -lm -pthread -o build/queue_room_test
 */
#define _GNU_SOURCE
#include <stdio.h>
#include "../graphics_second.c"
#define realloc(p, n) NULL
#include "../graphics_target.c"
#undef realloc

struct port_graphics_state port_graphics;
static unsigned release;

/* Advance the reader by whole entries just as the writer starts waiting. */
void port_time_enter(int part) { port_second_read += release; }
void port_time_leave(void) {}
void port_stop_begin(void) { abort(); }
void port_stop_end(void) {}
void port_target_window_answer(void) {}

/* The backend cleared the target and asked for comparison. No raster work may follow a failed allocation. */
int port_vulkan_on(void) { return 1; }
int port_vulkan_clear(struct port_target const *target, DWORD x, DWORD y, DWORD w, DWORD h, D3DCOLOR color) { return 2; }
int port_raster_unused(void) { return 1; }
void port_swizzled_row(DWORD *image, DWORD row, DWORD width, DWORD height, DWORD *pixels, int back) { abort(); }
int port_raster_clear(struct port_target const *target, DWORD x, DWORD y, DWORD w, DWORD h, DWORD mask, D3DCOLOR color)
{
	abort();
}
int port_raster_swizzled_close(struct port_target const *swizzled, struct port_target const *rows) { abort(); }
void port_vulkan_memory_range(DWORD physical, DWORD bytes, int why, int written) { abort(); }

/* Start with thirteen 128 KiB entries ending at the ring boundary. Explore all
   positions of the reader before and during a reservation, small or large.
   Further reads before a reservation reach the same states as one longer read. */
static int room(void)
{
	enum { unit = 128 * 1024, entries = 13 };
	for (int before = 0; before <= entries; before++)
		for (unsigned size = unit; size <= 448 * 1024; size += 320 * 1024)
		{
			unsigned const held = (entries - before) * unit;
			int const waits = held + size > PORT_SECOND_ROOM;
			for (int during = waits; during <= (waits ? entries - before : 0); during++)
			{
				port_second_filled = PORT_SECOND_ROOM;
				port_second_read = PORT_SECOND_ROOM - held;
				port_second_counted.most = entries * unit;
				release = during * unit;
				port_second_call(NULL, size - sizeof(struct port_second_head));
				unsigned const now = held - release + size;
				unsigned const peak = now > entries * unit ? now : entries * unit;
				if (port_second_filled - port_second_read != now || port_second_counted.most != peak)
				{
					fprintf(stderr, "FAIL read %d / reserve %u KiB / read %d while waiting, peak %lu expected %u\n",
						before, size / 1024, during, port_second_counted.most, peak);
					return 1;
				}
			}
		}
	return 0;
}

/* Check the two zero size words and count the failed comparison separately from the clear. */
int main(void)
{
	struct D3DPixelContainer row = {.Format = 0x12 << 8, .Data = 1};
	struct port_target target = {.width = 4, .height = 4};
	unsigned long counts[7];
	int bad = room();
	if (port_row_target_format(&row) != 0x12)
		bad = fprintf(stderr, "FAIL 1 by 1 linear target\n");
	row.Format = D3DFMT_A8R8G8B8 << 8;
	if (port_row_target_format(&row))
		bad = fprintf(stderr, "FAIL swizzled target taken for rows\n");
	port_swizzled_clear(&target, ~0u, 0);
	port_swizzled_counts(counts);
	if (counts[3])
		bad = fprintf(stderr, "FAIL backend clear / no rows for comparison, other clears %lu\n", counts[3]);
	return !!bad;
}
