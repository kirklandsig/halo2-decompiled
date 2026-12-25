/* port/runtime/time_stamp_test.cpp: the processor's time stamp counter as the
   game reads it. The game's own code reads it here: its timing counters
   (src/timing_counters_and_fixups.cpp), the physics library's clock (src/havok_processor_clock.cpp)
   and the wait for memory (include/texture_cache_allocation_retry.h). Each is held against the
   performance counter, which is the steady clock in nanoseconds, read before
   and after it, so a thread that is held up between two readings fails no
   check. Everything is done three times: while the rate is being measured, once
   it is known, and with the clock answering for good. */

#include "test.h"
#include "test_root.h"
#include "base_definitions.h"
#include "timing_counters_and_fixups.h"
#include "texture_cache_allocation_retry.h"
#include "havok_processor_clock.h"

extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);
extern "C" int __cdecl sprintf(char *text, char const *format, ...);
extern "C" void __cdecl port_time_stamp_test(int by_clock) PORT_C_LABEL("port_time_stamp_test");
extern "C" unsigned __int64 __cdecl port_time_stamp(void) PORT_C_LABEL("port_time_stamp");
timing_counter *timing_counter_start(timing_counter *c);
__int64 timing_counter_stop(timing_counter *c);
extern unsigned __int64 g_havok_clock_ticks_per_second;
/* the physics library's clock as its caller has it, an object with a table:
   the reading of the counter is the table's second entry */
#ifdef __i386__
void clock_read(void) __asm__("?havok_clock_get_ticks@c_havok_processor_clock@@UAE_KXZ");
#else
void clock_read(void) __asm__("?havok_clock_get_ticks@c_havok_processor_clock@@UAA_KXZ");
#endif
static void (*const g_clock_table[2])(void) = { 0, clock_read };
static struct { void (*const *table)(void); long rest; } g_clock = { g_clock_table, 0 };

/* ---- what the game's files and the wait call ---- */

static long g_pumps, g_kicks, g_tries;
s_page_cache_allocator *g_texture_cache_physical_memory;
long __stdcall texture_cache_borrow_memory(long, long, long, long) { g_tries++; return 0; }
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

/* the console's count for a time on the clock, and a counter that lies too far
   outside the two readings around it. A few parts in a million of a second or
   two, and the clock's own step, are far below the 50 us allowed */
static bool counts_with_clock(__int64 before, __int64 count, __int64 after)
{
	double const at = (double)count * (15.0 / 11.0);
	return at >= (double)before - 50000.0 && at <= (double)after + 50000.0;
}

/* ---- the registers around a reading ---- */

static __declspec(align(16)) float g_vectors[8][4], g_vectors_after[8][4];
static unsigned long g_after[6];
static double g_stack_after[2];

/* (on another processor the reading is a call like any other, which the
   compiler knows to keep what a call keeps) */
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
		/* where the clock gives way to the processor's counter the count may
		   step by the clock's own step; the game takes less than none for none */
		own->forward = own->forward && count >= last - 733;
		last = count;
		own->readings++;
		if (after > until)
			return 0;
	}
}

static void check_way(char const *way)
{
	char what[160];
#define WAY(text) (sprintf(what, "%s: %s", way, text), what)
	TEST_CHECK("port_time_stamp_scale", WAY("changes no register but EDX and EAX"), keeps_registers());

	/* the game's timing counter around a sleep */
	{
		timing_counter counter;
		__int64 const outside = now_ns();
		timing_counter_start(&counter);
		__int64 const inside = now_ns();
		Sleep(200);
		__int64 const inside_end = now_ns();
		__int64 const ticks = timing_counter_stop(&counter);
		__int64 const outside_end = now_ns();
		double const seconds = timing_ticks_to_seconds(ticks);
		TEST_CHECK("port_time_stamp_scale", WAY("the game's timer gives a sleep its length in seconds"),
			seconds >= (double)(inside_end - inside) * 1e-9 - 0.0001 && seconds <= (double)(outside_end - outside) * 1e-9 + 0.0001);
	}

	/* the wait for memory: it gives up when its time has passed, not before */
	{
		static s_page_cache_allocator cache;
		cache.page_count = 1;
		g_texture_cache_physical_memory = &cache;
		g_pumps = g_kicks = g_tries = 0;
		__int64 const start = now_ns();
		long const result = texture_cache_borrow_with_timeout(0x1000, 0, 0, 0, 30, 0.1f);
		__int64 const waited = now_ns() - start;
		TEST_CHECK("port_time_stamp_scale", WAY("the wait for memory lasts the tenth of a second it asks for"),
			result == 0 && g_pumps == 30 && g_kicks > 0 && waited >= 99900000);
	}

	/* the physics library's own measurement of the rate: of ten short tries it
	   takes the lowest, which a thread that is held up makes too low */
	{
		unsigned __int64 most = 0;
		for (long i = 0; i < 200 && most < 726000000; i++)
		{
			g_havok_clock_ticks_per_second = 0;
			unsigned __int64 const rate = ((c_havok_processor_clock *)&g_clock)->c_havok_processor_clock::havok_clock_get_ticks_per_second();
			most = rate > most ? rate : most;
		}
		TEST_CHECK("port_time_stamp_scale", WAY("the physics library finds the console's rate"),
			most >= 726000000 && most <= 741000000);
	}
#undef WAY
}

int main()
{
	test_own_root();

	/* from the first reading on, through the change to the processor's counter */
	for (long by_clock = 0; by_clock < 2; by_clock++)
	{
		s_reader readers[4];
		HANDLE threads[4];
		g_go = 0;
		port_time_stamp_test(by_clock);
		for (long i = 0; i < 4; i++)
		{
			readers[i].readings = 0;
			threads[i] = CreateThread(NULL, 0x4000, reader, &readers[i], 0, NULL);
		}
		g_go = 1;
		bool with_clock = true, forward = true;
		for (long i = 0; i < 4; i++)
		{
			WaitForSingleObject(threads[i], INFINITE);
			CloseHandle(threads[i]);
			with_clock = with_clock && readers[i].with_clock && readers[i].readings > 0;
			forward = forward && readers[i].forward;
		}
		TEST_CHECK("port_time_stamp_scale", by_clock ? "by the clock: four threads read the console's count" :
			"measured meanwhile: four threads read the console's count", with_clock);
		TEST_CHECK("port_time_stamp_scale", by_clock ? "by the clock: no thread sees it go back" :
			"measured meanwhile: no thread sees it go back", forward);
	}

	port_time_stamp_test(0);
	check_way("not measured yet");
	check_way("measured");
	{
		__int64 const before = now_ns();
		__int64 const count = (__int64)port_time_stamp();
		TEST_CHECK("port_time_stamp", "gives C code the same count", counts_with_clock(before, count, now_ns()));
	}
	port_time_stamp_test(1);
	check_way("by the clock");

	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
