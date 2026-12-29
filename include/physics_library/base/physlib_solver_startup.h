/* The start of the physics solver, once, when the program starts. */

#ifndef PHYSLIB_SOLVER_STARTUP_H
#define PHYSLIB_SOLVER_STARTUP_H

unsigned long __cdecl physlib_solver_startup_value_from_text(char const *text);
void __cdecl physlib_solver_startup();
extern unsigned char g_480c60;

#endif
