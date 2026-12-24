// @flags /O2 /arch:SSE /Gr
#include "unknown_11c920.h"
#include "hs.h"

// @retail 0x20a000
script_value __stdcall function_20a000(script_value v)
{
	v.b = (v.d == 0);
	return v;
}

// @retail 0x20a020
script_value __stdcall function_20a020(script_value v)
{
	v.b = (v.s == 0);
	return v;
}

// @retail 0x20a040
script_value __stdcall function_20a040(script_value v)
{
	const char *s = (const char *)v.d;
	const char *t = s + 1;
	char c;
	do
	{
		c = *s++;
	}
	while (c);
	v.d = (dword)(s - t);
	v.b = (v.d == 0);
	return v;
}

// @retail 0x20a070
script_value __stdcall function_20a070(script_value v)
{
	v.r = (real)v.s;
	return v;
}

// @retail 0x20a090
script_value __stdcall function_20a090(script_value v)
{
	v.r = (real)(int)v.d;
	return v;
}

// @retail 0x20a0b0
script_value __stdcall function_20a0b0(script_value v)
{
	v.r = (real)(v.s + 1);
	return v;
}

// @retail 0x20a0d0
script_value __stdcall function_20a0d0(script_value v)
{
	v.s = (short)(int)v.r;
	return v;
}

// @retail 0x20a0f0
int __stdcall function_20a0f0(script_value v)
{
	return (int)v.r;
}

// @retail 0x20a100
int __stdcall function_20a100(script_value v)
{
	return v.s;
}

// @retail 0x20a110
script_value __stdcall function_20a110(script_value v)
{
	volatile short *local_0 = &v.s;
	*local_0 = (short)v.w;
	return v;
}

// Slots of the type cast table g_4f5770 (hs_evaluation.cpp), wanted type * 62 + returned type; they start at
// zero, as in retail, and function_20a1a0 (unknown_20a130.cpp) stores these casts into them at run time
// (verified at 0x20a1b7..0x20a252: its stores go to 0x4f5c60, 0x4f5c64, ... inside the table at 0x4f5770). The
// names are the table's own slots, not storage of their own.
typedef script_value (__stdcall *script_cast_proc)(script_value);
typedef long (__stdcall *t_runtime_cast)(long);
extern t_runtime_cast g_4f5770[0x3e * 0x3e];
#define g_4f5c60 (*(script_cast_proc *)&g_4f5770[5 * 62 + 6])
#define g_4f5c64 (*(script_cast_proc *)&g_4f5770[5 * 62 + 7])
#define g_4f5c6c (*(script_cast_proc *)&g_4f5770[5 * 62 + 9])
#define g_4f5d5c (*(script_cast_proc *)&g_4f5770[6 * 62 + 7])
#define g_4f5d60 (*(script_cast_proc *)&g_4f5770[6 * 62 + 8])
#define g_4f5df0 (*(script_cast_proc *)&g_4f5770[6 * 62 + 44])
#define g_4f5e50 (*(script_cast_proc *)&g_4f5770[7 * 62 + 6])
#define g_4f5e58 (*(script_cast_proc *)&g_4f5770[7 * 62 + 8])
#define g_4f5f48 (*(script_cast_proc *)&g_4f5770[8 * 62 + 6])
#define g_4f5f4c (*(script_cast_proc *)&g_4f5770[8 * 62 + 7])
