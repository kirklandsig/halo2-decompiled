/* Check that the queue holds its lock while it compares an earlier draw with a later one
   (port_pipe_find_met in graphics_bands.c). Both the quick check and the full comparison
   read the earlier draw's slot. To retire a draw is to count it done and free its slot.
   Retirement needs the queue lock and would let another thread overwrite those ranges.
   So the test tries to take the lock during each comparison, and must fail.
   Also check which stages the queue and the bands can safely hash. */
#include "../graphics_queue.c"
#include "../graphics_meets.c"
#define TEST_NAME "bands"
#include "../host/host_test.h"

static int can_retire(void)
{
	if (pthread_mutex_trylock(&port_raster_queue_lock))
		return 0;
	pthread_mutex_unlock(&port_raster_queue_lock);
	return 1;
}

static int check_apart(struct port_pipe_draw const *later, struct port_pipe_draw const *earlier)
{
	test_check("the earlier draw keeps its slot during the quick check", !can_retire());
	return port_pipe_apart(later, earlier);
}

static int check_meets(struct port_pipe_draw const *later, struct port_pipe_draw const *earlier,
	unsigned long long *needs, int *passes)
{
	test_check("the earlier draw keeps its slot during the full comparison", !can_retire());
	return port_pipe_meets(later, earlier, needs, passes);
}

#define port_pipe_apart check_apart
#define port_pipe_meets check_meets
#include "../graphics_bands.c"

static unsigned size_queries;

/* Return the full texture size. This flat texture has one level and no other faces or slices. */
size_t port_raster_stage_bytes(struct port_sampler const *sampler)
{
	size_queries++;
	return sampler->size;
}

/* Check that the queue skips palettes an earlier draw may write and the bands
   skip palettes their own draw may write. Only the last entry overlaps. */
static void check_palette(void)
{
	DWORD colors[PORT_PALETTE_ENTRIES + 1] = { 0 };
	BYTE index = PORT_PALETTE_ENTRIES - 1;
	struct port_raster_queued *writer = &port_raster_queue[0], *reader = &port_raster_queue[1];
	struct port_sampler *s = &reader->pixel.samplers[0];
	struct port_pipe_draw *draw = &port_pipe_draws[1];
	reader->pixel_on = s->on = 1;
	s->bits = &index;
	s->size = 1;
	s->palette = colors;
	writer->target.bits = (BYTE *)&colors[index];
	writer->target.pitch = sizeof(DWORD);
	writer->target.height = 1;
	port_raster_queued_count = 1;
	port_raster_hashes(reader, &reader->pixel);
	test_check("the queue skips a palette an earlier draw writes", reader->hashes[0] == PORT_STAGE_HASH_SKIPPED);

	port_raster_drawn_count = 1;
	size_queries = 0;
	port_raster_hashes(reader, &reader->pixel);
	test_check("the queue measures the active texture once", size_queries == 1);
	colors[index]++;
	test_check("after retirement the queue detects a palette change",
		reader->hashes[0] > PORT_STAGE_HASH_SKIPPED && reader->hashes[0] != port_raster_sampler_hash(s, s->size));

	draw->q = reader;
	draw->bands = 1;
	reader->pixel.depth_bits = (BYTE *)&colors[index];
	reader->pixel.depth_pitch = sizeof(DWORD);
	reader->pixel.depth_height = 1;
	port_pipe_hashes(draw);
	test_check("the bands skip a palette that overlaps the depth buffer", draw->hashes[0] == PORT_STAGE_HASH_SKIPPED);
	reader->pixel.depth_bits = (BYTE *)&colors[index + 1];
	size_queries = 0;
	port_pipe_hashes(draw);
	test_check("the bands measure the active texture once", size_queries == 1);
	test_check("the bands hash a palette ending just before the depth buffer",
		draw->hashes[0] == port_raster_sampler_hash(s, s->size));
	colors[index]++;
	port_pipe_totals.check_failures = ~0ul;
	port_pipe_hashes_same(draw);
	port_pipe_hashes_same(draw);
	test_check("a full failure count stays past the reporting limit", port_pipe_totals.check_failures > PORT_PIPE_CHECK_LINES);
}

int main(void)
{
	unsigned long met[PORT_PIPE_DRAWS];
	BYTE pixels[4];
	struct port_pipe_draw *writer = &port_pipe_draws[0], *reader = &port_pipe_draws[1];
	port_pipe_set_range(writer->writes, pixels, 4, 1, 1, 0, PORT_RANGE_TARGET, 0);
	reader->reads[0] = writer->writes[0];
	writer->write_count = reader->read_count = 1;
	test_check("the reader waits for the writer", port_pipe_find_met(reader, 1, met) == 1 && met[0] == 0);
	test_check("the writer can retire after the comparison", can_retire());
	check_palette();
	return test_done();
}
