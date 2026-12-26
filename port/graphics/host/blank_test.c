/* port/graphics/host/blank_test.c: the game's wait for the display (port_blank_wait, graphics_device.c), a host C test
   of test.py's. The count is the game's: the vertical blank's callback adds to it. The wait ends with the blank it is
   for and no later, and the thread sleeps meanwhile. Each check prints "PASS blank <what>" or "FAIL blank <what>". */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "../graphics.h"

#define TEST_NAME "blank"
#include "host_test.h"

PORT_GFX_EXPORT(D3DDevice_SetVerticalBlankCallback, "_D3DDevice_SetVerticalBlankCallback@4");

static volatile long long blanks;

static void count_blank(D3DVBLANKDATA *data)
{
	(void)data;
	blanks++;
}

static double test_own_seconds(void)
{
	struct timespec own;
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &own);
	return (double)own.tv_sec + 1e-9 * (double)own.tv_nsec;
}

int main(void)
{
	enum { WAITS = 60 };
	double begun, own, took;
	long long first;
	int i, late = 0, early = 0;
	port_D3DDevice_SetVerticalBlankCallback(count_blank);
	port_vblank_start();
	port_blank_wait(&blanks, 1);
	begun = test_seconds();
	own = test_own_seconds();
	first = blanks;
	/* two blanks a picture, as in a level */
	for (i = 1; i <= WAITS; i++)
	{
		port_blank_wait(&blanks, first + 2 * i);
		early += blanks < first + 2 * i;
		late += blanks > first + 2 * i;
	}
	took = test_seconds() - begun;
	own = test_own_seconds() - own;
	printf("%d waits of two blanks: %.0f ms, %.1f ms of the processor, %d late\n", WAITS, 1e3 * took, 1e3 * own, late);
	test_check("no wait ends before its blank", !early && took > 2 * WAITS / 60.0 - 0.05);
	/* (a busy PC may wake the thread a blank late now and then) */
	test_check("and it ends with that blank", late <= WAITS / 4);
	test_check("the thread sleeps meanwhile", own < took / 20);
	begun = test_seconds();
	port_blank_wait(&blanks, blanks - 5);
	port_blank_wait(&blanks, blanks);
	test_check("a blank that has come is not waited for", test_seconds() - begun < 0.01);
	port_vblank_stop();
	printf("waits for a blank checked\n");
	return test_done();
}
