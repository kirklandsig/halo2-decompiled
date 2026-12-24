// The registered solver workspace owns a 16 KiB buffer aligned to a 16-byte boundary.
#include "havok_solver_workspace.h"

struct s_havok_fixed_solver_workspace : s_havok_solver_workspace
{
    REFERENCED_NEW_2D88A0(0x13)

    __declspec(align(16)) char buffer[0x4000];

    s_havok_fixed_solver_workspace() : s_havok_solver_workspace(buffer, sizeof(buffer)) {}
};

typedef char fixed_workspace_size[sizeof(s_havok_fixed_solver_workspace) == 0x4020 ? 1 : -1];

// @retail 0x3724b0
c_sized_reference_base *__cdecl havok_solver_workspace_create()
{
    return new s_havok_fixed_solver_workspace;
}
