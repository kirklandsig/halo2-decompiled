/* port/longrun/host/pace_test.cpp: the frames' pace while the count of
   vertical blanks comes round (test.py starts it just below 2^32): frames
   that take 0 to 60 ms at the game's pace of two blanks a frame, a late one
   shown at once. A hand-over that never comes back ends the program by its
   alarm. With an argument the program stops itself instead, as a PC's sleep
   stops the game, and says how many blanks come at once when it goes on.
   LONGRUN_SEED, for a run by hand, gives the frames other lengths. */
#include "test.h"

extern "C" int __cdecl usleep(unsigned);
extern "C" unsigned __cdecl alarm(unsigned);
extern "C" int __cdecl raise(int);
extern "C" char *__cdecl getenv(char const *);
extern "C" int __cdecl atoi(char const *);

static volatile long blanks;

static void __cdecl blank(D3DVBLANKDATA *)
{
	blanks++;
}

int main(int count, char **)
{
	enum { STOP = 19 };                /* the signal that stops a program (SIGSTOP) */
	enum { LONGEST = 4 };              /* blanks: twice the pace */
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
	/* sixty frames, the longest hand-over in blanks */
	char const *text = getenv("LONGRUN_SEED");
	unsigned seed = text ? (unsigned)atoi(text) : 1;
	long longest = 0;
	alarm(20);
	for (int i = 0; i < 60; i++)
	{
		seed = seed * 1103515245u + 12345u;
		usleep((seed >> 16) % 60000);
		long const before = blanks;
		D3DDevice_Swap(0);
		if (blanks - before > longest)
			longest = blanks - before;
	}
	printf("60 frames, longest hand-over %ld blanks\n", longest);
	return longest > LONGEST;
}
