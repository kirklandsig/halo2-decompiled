// The solver uses a reference-counted view of a block of working memory.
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

c_sized_reference_base *__cdecl havok_solver_workspace_create();

#endif
