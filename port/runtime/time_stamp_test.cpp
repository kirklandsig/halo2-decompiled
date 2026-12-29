/* port/runtime/time_stamp_test.cpp: check that the game reads the processor's
   time stamp counter at the console's rate. Start at main for the checks.

   On x86, port/compat/msvc.h adds a call after rdtsc to replace the hardware
   count with the console count. The tests check that other registers survive
   the call and that simultaneous readers see time move forward.

   The tests also use the game's own timing counters (src/base/timing_counters_and_fixups.cpp),
   the physics library's clock (src/physics_library/base/physlib_processor_clock.cpp) and the wait
   for memory (include/rendering/texture_cache_allocation_retry.h). They compare these
   with the performance counter, which gives steady time in nanoseconds.
   For individual readings they take the time before and after each reading. */

#include "test.h"
#include "test_root.h"
#include "base_definitions.h"
#include "timing_counters.h"
#include "texture_cache_allocation_retry.h"
#include "physlib_processor_clock.h"

extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);
extern "C" unsigned __int64 __cdecl port_time_stamp(void) PORT_C_LABEL("port_time_stamp");
timing_counter *timing_counter_start(timing_counter *c);
__int64 timing_counter_stop(timing_counter *c);
extern unsigned __int64 g_physlib_clock_ticks_per_second;
/* the physics library's clock as its caller has it, an object with a table:
   the reading of the counter is the table's second entry */
#ifdef __i386__
void clock_read(void) __asm__("?physlib_clock_get_ticks@c_physlib_processor_clock@@UAE_KXZ");
#else
void clock_read(void) __asm__("?physlib_clock_get_ticks@c_physlib_processor_clock@@UAA_KXZ");
#endif
static void (*const g_clock_table[2])(void) = { 0, clock_read };
static struct { void (*const *table)(void); long rest; } g_clock = { g_clock_table, 0 };

/* ---- what the game's files and the wait call ---- */

static long g_pumps, g_kicks;
s_page_cache_allocator *g_texture_cache_physical_memory;
long __stdcall texture_cache_borrow_memory(long, long, long, long) { return 0; }
void texture_cache_update_frame(void) { g_pumps++; }
extern "C" void __stdcall D3DDevice_KickPushBuffer(void) { g_kicks++; }
extern "C" void __stdcall D3DDevice_IsBusy(void) {}
extern "C" BOOL __stdcall D3DResource_IsBusy(D3DResource *) { return 0; }
extern "C" void __stdcall D3DResource_BlockUntilNotBusy(D3DResource *) {}

static __int64 now_ns(void)
{
	__int64 count = 0;
	QueryPerformanceCounter(&count);
	return count;
}

/* Return true if the count falls between the two clock readings,
   allowing three nanoseconds on either side. Each tick lasts 15/11
   of a nanosecond. The counter drops any fraction of a tick. */
static bool counts_with_clock(__int64 before, __int64 count, __int64 after)
{
	double const at = (double)count * (15.0 / 11.0);
	return at >= (double)before - 3.0 && at <= (double)after + 3.0;
}

/* ---- the registers around a reading ---- */

static __declspec(align(16)) float g_vectors[8][4], g_vectors_after[8][4];
static unsigned long g_after[5];
static double g_stack_after[2];

/* Return true if reading the counter on x86 preserves ECX, EBX, ESI, EDI,
   the stack pointer, the floating-point values and the vector registers.
   In __asm an index counts bytes: g_after[16] there is g_after[4] in C.
   Other processors use an ordinary function call, so the compiler handles
   register preservation and this check returns true. */
#ifndef __i386__
static bool keeps_registers(void) { return true; }
#else
static bool keeps_registers(void)
{
	static double const one = 1.25, two = -7.5;
	for (long i = 0; i < 32; i++)
	{
		g_vectors[i / 4][i % 4] = 3.5f * i + 1.0f;
		g_vectors_after[i / 4][i % 4] = 0.0f;
	}
	__asm
	{
		pushad
		movaps xmm0, g_vectors[0]
		movaps xmm1, g_vectors[16]
		movaps xmm2, g_vectors[32]
		movaps xmm3, g_vectors[48]
		movaps xmm4, g_vectors[64]
		movaps xmm5, g_vectors[80]
		movaps xmm6, g_vectors[96]
		movaps xmm7, g_vectors[112]
		fld one
		fld two
		mov ecx, 0x11111111
		mov ebx, 0x22222222
		mov esi, 0x33333333
		mov edi, 0x44444444
		mov g_after[16], esp
		rdtsc
		mov g_after[0], ecx
		mov g_after[4], ebx
		mov g_after[8], esi
		mov g_after[12], edi
		sub g_after[16], esp
		fstp g_stack_after[0]
		fstp g_stack_after[8]
		movaps g_vectors_after[0], xmm0
		movaps g_vectors_after[16], xmm1
		movaps g_vectors_after[32], xmm2
		movaps g_vectors_after[48], xmm3
		movaps g_vectors_after[64], xmm4
		movaps g_vectors_after[80], xmm5
		movaps g_vectors_after[96], xmm6
		movaps g_vectors_after[112], xmm7
		popad
	}
	bool same = g_after[0] == 0x11111111 && g_after[1] == 0x22222222 && g_after[2] == 0x33333333 &&
		g_after[3] == 0x44444444 && g_after[4] == 0 && g_stack_after[0] == two && g_stack_after[1] == one;
	for (long i = 0; i < 32; i++)
		same = same && g_vectors_after[i / 4][i % 4] == g_vectors[i / 4][i % 4];
	return same;
}
#endif

/* Return the count the game gets when rdtsc itself gives 0, as on a PC whose counter began again at 0 when it woke
   from a sleep. */
#ifdef __i386__
static __declspec(naked) __int64 __cdecl count_after_sleep(void)
{
	__asm
	{
		xor eax, eax
		xor edx, edx
		call port_time_stamp_in_place
		ret
	}
}
#endif

/* ---- several threads at once ---- */

static volatile long g_go;

struct s_reader
{
	long readings;
	bool with_clock, forward;
};

static unsigned long __stdcall reader(void *parameter)
{
	s_reader *own = (s_reader *)parameter;
	__int64 last = 0;
	own->with_clock = own->forward = true;
	while (!g_go)
		SwitchToThread();
	__int64 const until = now_ns() + 100000000;
	for (;;)
	{
		__int64 const before = now_ns();
		__int64 const count = timing_read_timestamp_counter();
		__int64 const after = now_ns();
		own->with_clock = own->with_clock && counts_with_clock(before, count, after);
		own->forward = own->forward && count >= last;
		last = count;
		own->readings++;
		if (after > until)
			return 0;
	}
}

/* ---- the checks ---- */

static void check_registers(void)
{
	TEST_CHECK("port_time_stamp_in_place", "changes no register but EDX and EAX", keeps_registers());
#ifdef __i386__
	__int64 const before = now_ns();
	__int64 const count = count_after_sleep();
	TEST_CHECK("port_time_stamp_in_place", "a counter that began again at 0 changes nothing",
		counts_with_clock(before, count, now_ns()));
#endif
}

static const __int64 tolerance_ns = 100000;

/* the game's timing counter around a sleep */
static void check_timing_counter(void)
{
	double const tolerance_seconds = tolerance_ns * 1e-9;
	timing_counter counter;
	__int64 const outside = now_ns();
	timing_counter_start(&counter);
	__int64 const inside = now_ns();
	Sleep(200);
	__int64 const inside_end = now_ns();
	__int64 const ticks = timing_counter_stop(&counter);
	__int64 const outside_end = now_ns();
	double const seconds = timing_ticks_to_seconds(ticks);
	TEST_CHECK("port_time_stamp_in_place", "the game's timer gives a sleep its length in seconds",
		seconds >= (double)(inside_end - inside) * 1e-9 - tolerance_seconds &&
		seconds <= (double)(outside_end - outside) * 1e-9 + tolerance_seconds);
}

/* Check that the failed request for memory waits at least a tenth of a
   second, allowing 100 microseconds for timing error. */
static void check_wait_for_memory(void)
{
	static s_page_cache_allocator cache;
	__int64 const requested_ns = 100000000;
	long const updates = 30;
	cache.page_count = 1;
	g_texture_cache_physical_memory = &cache;
	g_pumps = g_kicks = 0;
	__int64 const start = now_ns();
	long const result = texture_cache_borrow_with_timeout(0x1000, 0, 0, 0, updates, (float)(requested_ns * 1e-9));
	__int64 const waited = now_ns() - start;
	TEST_CHECK("port_time_stamp_in_place", "the wait for memory lasts the tenth of a second it asks for",
		result == 0 && g_pumps == updates && g_kicks > 0 && waited >= requested_ns - tolerance_ns);
}

/* Check that the physics library measures the console's clock rate.
   The library takes the lowest of ten short measurements. A delay in
   the thread can make that rate too low. Repeat the calibration up to
   200 times and keep the highest rate until it reaches the lower limit. */
static void check_physics_rate(void)
{
	unsigned __int64 most = 0;
	for (long i = 0; i < 200 && most < 726000000; i++)
	{
		g_physlib_clock_ticks_per_second = 0;
		unsigned __int64 const rate = ((c_physlib_processor_clock *)&g_clock)->c_physlib_processor_clock::physlib_clock_get_ticks_per_second();
		most = rate > most ? rate : most;
	}
	/* the console's 733 MHz, to about one part in a hundred */
	TEST_CHECK("port_time_stamp_in_place", "the physics library finds the console's rate",
		most >= 726000000 && most <= 741000000);
}

static void check_threads(void)
{
	s_reader readers[4];
	HANDLE threads[4];
	bool with_clock = true, forward = true;
	for (long i = 0; i < 4; i++)
	{
		readers[i].readings = 0;
		threads[i] = CreateThread(NULL, 0x4000, reader, &readers[i], 0, NULL);
	}
	g_go = 1;
	for (long i = 0; i < 4; i++)
	{
		WaitForSingleObject(threads[i], INFINITE);
		CloseHandle(threads[i]);
		with_clock = with_clock && readers[i].with_clock && readers[i].readings > 0;
		forward = forward && readers[i].forward;
	}
	TEST_CHECK("port_time_stamp_in_place", "four threads read the console's count", with_clock);
	TEST_CHECK("port_time_stamp_in_place", "no thread sees it go back", forward);
}

int main()
{
	test_own_root();
	check_threads();
	check_registers();
	check_timing_counter();
	check_wait_for_memory();
	check_physics_rate();
	__int64 const before = now_ns();
	__int64 const count = (__int64)port_time_stamp();
	TEST_CHECK("port_time_stamp", "gives C code the same count", counts_with_clock(before, count, now_ns()));
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
