/* Read two levels while the device looks for space in a crowded cache.
   Add -fsanitize=thread to check the accesses by the two threads.

   clang -std=gnu99 -O2 -g -ffunction-sections -fdata-sections -Wl,--gc-sections -Iport/platform -Wno-ignored-attributes \
       port/graphics/host/kept_test.c port/graphics/graphics_texel_reads.c -lm -pthread -o build/kept_test
 */
#define _GNU_SOURCE
#include <pthread.h>
#include "../graphics_kept.c"

#define TEST_NAME "kept"
#include "host_test.h"

static BYTE bits[2][16];
static struct port_plan_level levels[2];

static void *read_both(void *unused)
{
	for (unsigned i = 0; i < 2; i++)
		port_kept_of(&levels[i]);
	return NULL;
}

/* Setup asks first. If it leaves the choice open the band reads the level. */
static struct port_kept_level const *draw(void)
{
	port_pixel_kept_moved();
	levels[0].kept = NULL;
	port_kept_ask(&levels[0], 1);
	return port_kept_at(&levels[0]);
}

static void test_changes(void)
{
	struct port_kept_level const *k = levels[0].kept;
	unsigned changes = 0;
	while (changes < 32)
	{
		bits[0][0]++;
		changes++;
		if (!draw())
			break;
	}
	test_check("frequent changes send the draw to memory", changes < 32 && changes > PORT_KEPT_FREE_CHANGES);
	for (unsigned i = 0; i <= PORT_KEPT_UNREAD / PORT_KEPT_MOVE; i++)
		draw();
	test_check("unchanged bytes are not counted again", port_kept_count_of(PORT_TOLD_CHANGED) == changes);
	port_kept_crowded = 1;
	port_pixel_kept_tidy(2, 1);
	test_check("space stays reserved for the last reader", k->retired && k->texels);
	port_pixel_kept_tidy(2, 2);
	test_check("the old rows no longer take space", !k->texels && port_kept_bytes == PORT_KEPT_BYTES - 1024);
	for (unsigned i = 0; i < PORT_KEPT_TIMES; i++)
		k = draw();
	test_check("a stable texture at the same address can be kept again",
		k && k->texels[0] == (0xff000000u | bits[0][0] * 0x010101u));
}

int main(void)
{
	pthread_t worker;
	for (unsigned i = 0; i < 2; i++)
	{
		levels[i].read = PORT_PLAN_READ_SWIZZLED;
		levels[i].s.bits = bits[i];
		levels[i].s.width = levels[i].s.height = 4;
		levels[i].s.kind = PORT_TEXEL_Y8;
	}
	for (unsigned i = 1; i < PORT_KEPT_TIMES; i++)
	{
		port_pixel_kept_moved();
		read_both(NULL);
	}
	/* The fourth read is late enough for the first three to look old.
	   One decode fits. The other asks for another scan. */
	port_kept_beats += PORT_KEPT_UNREAD + 1;
	port_kept_bytes = PORT_KEPT_BYTES - 1024;
	port_kept_crowded = 1;
	if (pthread_create(&worker, NULL, read_both, NULL))
		return 1;
	port_pixel_kept_tidy(1, 0);
	pthread_join(worker, NULL);
	port_pixel_kept_tidy(1, 1);
	test_check("the new rows survive the scan and the second level reads memory",
		levels[0].kept && levels[0].kept->texels && !levels[0].kept->retired && levels[1].kept == port_kept_none);
	if (!test_failures)
		test_changes();
	return test_done();
}
