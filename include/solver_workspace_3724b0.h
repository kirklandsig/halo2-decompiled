// The solver uses a reference-counted view of a block of working memory.
#ifndef SOLVER_WORKSPACE_3724B0_H
#define SOLVER_WORKSPACE_3724B0_H

#include "reference_base_318970.h"

struct solver_workspace_3724b0 : reference_base_318970
{
    char *data;
    long size;
    unsigned char active;

    solver_workspace_3724b0(char *storage, long bytes) : data(storage), size(bytes), active(0) {}
};

c_sized_reference_a9ef0 *__cdecl function_3724b0();

#endif
