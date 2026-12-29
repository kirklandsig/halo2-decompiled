/* The physics solver uses this block of memory for the bodies, rows and operations of one island.
   An island is a group of bodies that the solver processes together. If the island needs more
   space, the solver takes the rest from the allocator. */

#ifndef PHYSLIB_SOLVER_WORKSPACE_H
#define PHYSLIB_SOLVER_WORKSPACE_H

#include "physlib_reference_base.h"

struct s_physlib_solver_workspace : c_physlib_reference_base
{
	char *data;
	long size; /* In bytes. */
	unsigned char active; /* Set while an island is being solved. */

	s_physlib_solver_workspace(char *storage, long bytes) : data(storage), size(bytes), active(0) {}
};

/* Create and return the solver workspace with its own 16 KiB buffer.
   The service that hands the workspace out calls this once, when the library starts. */
c_sized_reference_base *__cdecl physlib_solver_workspace_create();

#endif
