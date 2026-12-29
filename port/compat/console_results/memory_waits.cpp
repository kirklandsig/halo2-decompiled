// Check the texture cache's retry timeouts and the game's conversion of counter ticks to seconds.
// The game assumes 733,333,333 ticks per second. The port supplies that rate through msvc.h.
// @with port/runtime/clock_threads.c port/runtime/game_waits.c port/compat/msvc_runtime.c

#include "../../../src/base/timing_counters_and_fixups.cpp"
#include "../../../include/rendering/texture_cache_allocation_retry.h"
#include "check.h"

/* Give the cache one page and make every request for memory fail. */
static s_page_cache_allocator port_cache;
s_page_cache_allocator *g_texture_cache_physical_memory = &port_cache;
static int port_request_count, port_updates;

long __stdcall texture_cache_borrow_memory(long, long, long, long)
{
	port_request_count++;
	return 0;
}
void texture_cache_update_frame(void) { port_updates++; }
extern "C" int __stdcall QueryPerformanceCounter(__int64 *count); /* the runtime's: 1,000,000,000 a second */

static double port_seconds(void)
{
	__int64 count;

	QueryPerformanceCounter(&count);
	return (double)count * 1.0e-9;
}

static void port_test(void)
{
	long const port_requested_bytes = 64 * 1024;
	double const retry_tolerance_seconds = 0.001;
	double const counter_sample_seconds = 0.05;
	double const counter_tolerance_seconds = 1.0e-6;
	/* After this many cache updates, retries check the time elapsed since the first request. */
	static struct { long updates_before_time_check; real seconds; } const waits[] = {
		{ k_texture_loan_short_updates, k_texture_loan_short_seconds },
		{ k_texture_cache_borrow_maximum_updates, k_texture_cache_borrow_timeout_seconds }
	};

	port_cache.page_count = 1;
	for (int i = 0; i < NUMBEROF(waits); i++)
	{
		port_request_count = port_updates = 0;
		double const start = port_seconds();
		long const memory = texture_cache_borrow_with_timeout(port_requested_bytes, 0, 0, 0,
			waits[i].updates_before_time_check, waits[i].seconds);
		double const length = port_seconds() - start;
		printf("a wait of up to %g seconds is given up after %.3f, having asked %s than %ld times\n",
			waits[i].seconds, length, port_request_count > waits[i].updates_before_time_check ? "more" : "no more",
			waits[i].updates_before_time_check);
		port_check(!memory && port_updates == waits[i].updates_before_time_check,
			"the cache is asked to let go of old pictures first");
		port_check(length >= waits[i].seconds - retry_tolerance_seconds, "the wait is not given up too soon");
	}

	/* Read the runtime clock just inside and outside the game's timed interval to bound its duration. */
	timing_counter counter;
	double const start = port_seconds();
	timing_counter_start(&counter);
	double const inside = port_seconds();
	while (port_seconds() < inside + counter_sample_seconds)
		;
	double const least = port_seconds() - inside, counted = timing_ticks_to_seconds(timing_counter_stop(&counter));
	double const most = port_seconds() - start;
	printf("%.4f to %.4f seconds are %.4f to the game\n", least, most, counted);
	port_check(counted >= least - counter_tolerance_seconds && counted <= most + counter_tolerance_seconds,
		"a counter's seconds are seconds");
}
