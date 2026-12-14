/* port/link/stand_ins.cpp: stand-ins a run asks for, for game globals that
   nothing in the game source sets but that a run past a given point needs.

   Each stand-in is off unless port/link.py's --stand-in NAME asks for it
   (link.py then compiles this file with PORT_LINK_STAND_IN_NAME defined;
   with none asked the file is empty). A stand-in never replaces the game's
   own definition: the game file still defines the global, and the
   stand-in only gives it a value before the game's main runs, so the
   game's objects and the image's lists are the same with or without it.
   When it sets the value it says so on the standard output, as
   "port link: stand-in: ...", and link.py lists those lines in run.txt
   (printf and fflush, which the compiler layer's stdio.h declares).
   The global stays the game source's question (port/link/README.md, "Where
   the run stops"); a stand-in is how a measurement passes it meanwhile.

   Built as a game file is (port/link.py builds port/link/*.cpp with the
   game's own command), so each global below has the game's object name on
   every compiler and target: the declarations are the game's own. */

#include <stdio.h>

#ifdef PORT_LINK_STAND_IN_g_484b38

/* Stop 8: the physics solver's scratch block. src/unknown_31c100.cpp
   defines the pointer and reads it at each physics step (the buffer at +8,
   its size at +0xc, a flag at +0x10 it sets and clears); nothing in the
   game source writes the pointer, so the level's first physics step writes
   through a null pointer. The stand-in points it at a zero-filled record
   of its own: no buffer and a size of 0, so each step lays its workspace
   out from the allocator's stack area, as the step's own fallback does
   when the buffer is too small. The record is larger than the game's
   (0x14 bytes), whose layout the game file keeps to itself. */

struct scratch_31c100;
extern scratch_31c100 *g_484b38;

static union
{
	unsigned char bytes[0x40];
	long align;
} port_link_scratch_31c100;

struct port_link_stand_in_g_484b38
{
	port_link_stand_in_g_484b38()
	{
		if (!g_484b38)
		{
			g_484b38 = (scratch_31c100 *)&port_link_scratch_31c100;
			printf("port link: stand-in: g_484b38 points at a zero-filled record of %u bytes "
				"(stop 8: the physics solver's scratch block)\n", (unsigned)sizeof(port_link_scratch_31c100));
		}
		else
		{
			printf("port link: stand-in: g_484b38 already set, left as it is\n");
		}
		fflush(0);
	}
};

static port_link_stand_in_g_484b38 port_link_stand_in_g_484b38_now;

#endif
