/* Try to retire the oldest draw while the queue compares it with a later draw.
   Both the quick check and the full comparison read its slot. Retirement needs
   the queue lock and would let another thread overwrite those ranges. */
#include "../graphics_meets.c"
#define TEST_NAME "bands"
#include "../host/host_test.h"

unsigned long port_raster_drawn_count;
pthread_mutex_t port_raster_queue_lock = PTHREAD_MUTEX_INITIALIZER;

static int can_retire(void)
{
	if (pthread_mutex_trylock(&port_raster_queue_lock))
		return 0;
	pthread_mutex_unlock(&port_raster_queue_lock);
	return 1;
}

static int check_apart(struct port_pipe_draw const *n, struct port_pipe_draw const *m)
{
	test_check("the earlier draw keeps its slot during the quick check", !can_retire());
	return port_pipe_apart(n, m);
}

static int check_meets(struct port_pipe_draw const *n, struct port_pipe_draw const *m,
	unsigned long long *needs, int *passes)
{
	test_check("the earlier draw keeps its slot during the full comparison", !can_retire());
	return port_pipe_meets(n, m, needs, passes);
}

#define port_pipe_apart check_apart
#define port_pipe_meets check_meets
#include "../graphics_bands.c"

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
	return test_done();
}
