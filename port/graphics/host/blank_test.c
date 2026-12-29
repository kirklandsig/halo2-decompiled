/* port/graphics/host/blank_test.c: the game's wait for the display (port_blank_wait, graphics_device.c), a host C test
   of test.py's. The count is the game's: the vertical blank's callback adds to it. The wait ends with the blank
   it is for and never earlier, and the thread sleeps meanwhile. The callback holds back the next blank so a late
   wakeup on a busy PC need not change the count. See count_blank for the limit on these pauses.
   Each check prints "PASS blank <what>" or "FAIL blank <what>". */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

#include "../graphics.h"

#define TEST_NAME "blank"
#include "host_test.h"

PORT_GFX_CALL(D3DDevice_SetVerticalBlankCallback);

static volatile long long blanks;
static volatile long long awaited = -1; /* the count that the test waits for, at which count_blank holds the blanks */

/* Counts each blank and holds back the next one until the test asks for another.
   A wait that misses its blank could otherwise block forever. All calls share a
   limit of 30,000 one-millisecond sleeps. Once they run out, the count advances
   again and exposes the late wait. */
static void count_blank(D3DVBLANKDATA *data)
{
	static int left = 30000;
	(void)data;
	while (blanks == awaited && left)
	{
		usleep(1000);
		left--;
	}
	blanks++;
}

/* waits for COUNT, and gives the count that has come by then */
static long long blanks_after_wait(long long count)
{
	awaited = count;
	port_blank_wait(&blanks, count);
	return blanks;
}

static double thread_processor_seconds(void)
{
	struct timespec cpu;
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu);
	return (double)cpu.tv_sec + 1e-9 * (double)cpu.tv_nsec;
}

int main(void)
{
	enum { WAITS = 60, DEFAULT_REFRESH_HZ = 60, BLANKS_PER_PICTURE = 2, STARTUP_BLANK_LIMIT = 1000 };
	double const allowance_seconds = 0.05;
	double const cpu_fraction_denominator = 20.0;   /* At most 1/20 of elapsed time on the processor. */
	double begun, cpu, took;
	long long first;
	int i, late = 0, early = 0;
	port_D3DDevice_SetVerticalBlankCallback(count_blank);
	port_vblank_start();
	/* If the target passed before the wait began, try again while it is below the startup limit. */
	do
		first = blanks + BLANKS_PER_PICTURE;
	while (blanks_after_wait(first) != first && first < STARTUP_BLANK_LIMIT);
	begun = test_seconds();
	cpu = thread_processor_seconds();
	/* two blanks a picture, as in a level */
	for (i = 1; i <= WAITS; i++)
	{
		long long const expected = first + BLANKS_PER_PICTURE * i;
		long long const come = blanks_after_wait(expected);
		early += come < expected;
		late += come > expected;
	}
	took = test_seconds() - begun;
	cpu = thread_processor_seconds() - cpu;
	printf("%d waits of two blanks: %.0f ms, %.1f ms of the processor, %d late\n", WAITS, 1e3 * took, 1e3 * cpu, late);
	test_check("no wait ends before its blank",
		!early && took > BLANKS_PER_PICTURE * WAITS / (double)DEFAULT_REFRESH_HZ - allowance_seconds);
	test_check("and it ends with that blank", !late);
	test_check("the thread sleeps meanwhile", cpu < took / cpu_fraction_denominator);
	/* (The count is still at AWAITED, so count_blank holds back the next blank.
	   A wait that slept until that blank would change the count.) */
	first = blanks;
	port_blank_wait(&blanks, first - 5);
	port_blank_wait(&blanks, first);
	test_check("a blank that has come is not waited for", blanks == first);
	awaited = -1;
	port_vblank_stop();
	printf("waits for a blank checked\n");
	return test_done();
}
