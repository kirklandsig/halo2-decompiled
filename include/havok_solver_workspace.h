/* The solver works in one block of memory, which a counted reference describes. */

#ifndef HAVOK_SOLVER_WORKSPACE_H
#define HAVOK_SOLVER_WORKSPACE_H

#include "havok_reference_base.h"

struct s_havok_solver_workspace : c_havok_reference_base
{
	char *data;
	long size;
	unsigned char active;

	s_havok_solver_workspace(char *storage, long bytes) : data(storage), size(bytes), active(0) {}
};

/* The service that hands the workspace out calls this once, when the library starts. */
c_sized_reference_base *__cdecl havok_solver_workspace_create();

#endif
