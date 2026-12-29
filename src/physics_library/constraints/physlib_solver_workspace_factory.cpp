// The physics solver lays out the bodies, rows and operations of an island in one block of memory. This file
// makes the block that the library has from the start, 16 KiB aligned to a 16-byte boundary.
#include "physlib_solver_workspace.h"
#include "layout_checks.h"

struct s_physlib_fixed_solver_workspace : s_physlib_solver_workspace
{
	PHYSLIB_REFERENCED_NEW(k_physlib_service_memory_class)

	__declspec(align(16)) char buffer[0x4000];

	s_physlib_fixed_solver_workspace() : s_physlib_solver_workspace(buffer, sizeof(buffer)) {}
};

CHECK_SIZE(s_physlib_fixed_solver_workspace, 0x4020);

// Makes the workspace. The library's registration record calls it at startup.
// @retail 0x3724b0
c_sized_reference_base *__cdecl physlib_solver_workspace_create()
{
	return new s_physlib_fixed_solver_workspace;
}
