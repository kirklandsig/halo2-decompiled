// Create the registered workspace and its inline storage for the solver.
#include "solver_workspace_3724b0.h"

struct fixed_workspace_3724b0 : solver_workspace_3724b0
{
    REFERENCED_NEW_2D88A0(0x13)

    __declspec(align(16)) char buffer[0x4000];

    fixed_workspace_3724b0() : solver_workspace_3724b0(buffer, sizeof(buffer)) {}
};

typedef char workspace_block_size_3724b0[sizeof(fixed_workspace_3724b0) == 0x4020 ? 1 : -1];

// @retail 0x3724b0
c_sized_reference_a9ef0 *__cdecl function_3724b0()
{
    return new fixed_workspace_3724b0;
}
