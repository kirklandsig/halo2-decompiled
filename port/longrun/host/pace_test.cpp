/* This program checks frame timing as the vertical blank count wraps around.
   test.py starts the count just below 2^32. Each frame asks for a delay under 60 ms.
   The test allows two blanks per frame and shows a late frame at once.
   The test fails if D3DDevice_Swap takes more than four blanks after subtracting
   time that either the caller or the vertical blank thread waits for a processor.
   A 120-second alarm ends the program if the frame loop hangs.
   With an argument, the program stops itself as a sleeping PC stops the game.
   It reports how many blanks arrive in the first 0.2 seconds after it resumes.
   Set LONGRUN_SEED to try other frame lengths in a manual run. */
#include "test.h"

extern "C" unsigned __cdecl alarm(unsigned);
extern "C" int __cdecl raise(int);
extern "C" int __cdecl gettid(void);

static volatile long blanks;
static volatile int blanks_thread;

static void __cdecl blank(D3DVBLANKDATA *)
{
	blanks_thread = gettid();
	blanks++;
}

/* how many blanks' time a thread has been ready to run so far and had no processor */
static double kept_waiting(int thread)
{
	const double blanks_per_second = 60.0, nanoseconds_per_second = 1e9;
	char name[64];
	unsigned __int64 ran = 0, waited = 0;
	sprintf(name, "/proc/self/task/%d/schedstat", thread);
	void *const times = fopen(name, "r");
	if (times)
	{
		fscanf(times, "%llu %llu", &ran, &waited);
		fclose(times);
	}
	return (double)(__int64)waited * (blanks_per_second / nanoseconds_per_second);
}

int main(int count, char **)
{
	enum { STOP = 19 };                /* the signal that stops a program (SIGSTOP) */
	enum { MOST_BLANKS_ALLOWED = 4 };              /* blanks: twice the pace */
	D3DPRESENT_PARAMETERS parameters;
	void *device = NULL;
	memset(&parameters, 0, sizeof(parameters));
	parameters.BackBufferWidth = 640;
	parameters.BackBufferHeight = 480;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.EnableAutoDepthStencil = TRUE;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.FullScreen_PresentationInterval = 2 | D3DPRESENT_INTERVAL_IMMEDIATE;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&device);
	if (!device)
		return 1;
	D3DDevice_SetVerticalBlankCallback(blank);
	/* stopped after 0.3 s; test.py lets it go on */
	if (count > 1)
	{
		usleep(300000);
		long const before = blanks;
		raise(STOP);
		usleep(200000);
		printf("blanks in the 0.2 s after the stop: %ld\n", blanks - before);
		return 0;
	}
	/* Time sixty calls of D3DDevice_Swap and keep the longest, in blanks (the "hand-over" of the report).
	   Time spent waiting for a processor is taken off only when a call is over the limit. */
	char const *text = getenv("LONGRUN_SEED");
	unsigned seed = text ? (unsigned)atoi(text) : 1;
	long longest = 0;
	alarm(120);
	for (int i = 0; i < 60; i++)
	{
		seed = seed * 1103515245u + 12345u;
		usleep((seed >> 16) % 60000);
		double const waited = kept_waiting(gettid()) + kept_waiting(blanks_thread);
		long const before = blanks;
		D3DDevice_Swap(0);
		long const took = blanks - before;
		long const excused = took > MOST_BLANKS_ALLOWED ? (long)(kept_waiting(gettid()) + kept_waiting(blanks_thread) - waited) : 0;
		if (took - excused > longest)
			longest = took - excused;
	}
	printf("60 frames, longest hand-over %ld blanks\n", longest);
	return longest > MOST_BLANKS_ALLOWED;
}
