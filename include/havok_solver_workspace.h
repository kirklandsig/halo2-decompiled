/* The block of memory in which the physics solver lays out the bodies, rows and operations of an island. An island
   that needs more takes the rest from the allocator. */

#ifndef HAVOK_SOLVER_WORKSPACE_H
#define HAVOK_SOLVER_WORKSPACE_H

#include "havok_reference_base.h"

struct s_havok_solver_workspace : c_havok_reference_base
{
	char *data;
	long size; /* In bytes. */
	unsigned char active; /* Set while an island is being solved. */

	s_havok_solver_workspace(char *storage, long bytes) : data(storage), size(bytes), active(0) {}
};

/* Create and return the solver workspace with its own 16 KiB buffer.
   The service that hands the workspace out calls this once, when the library starts. */
c_sized_reference_base *__cdecl havok_solver_workspace_create();

#endif
