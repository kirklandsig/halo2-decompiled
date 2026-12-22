/* Answer the game's movie calls when no movie can be opened. */
#include <stddef.h>

typedef void *(__stdcall *movie_allocate)(unsigned long);
typedef void (__stdcall *movie_release)(void *);

/* the game offers its own memory for a movie's buffers; with no movie ever
   open there is nothing to put in it */
int __stdcall BinkSetMemory(movie_allocate allocate, movie_release release)
    __asm__("?BinkSetMemory@@YGHP6GPAXK@ZP6GXPAX@Z@Z");
int __stdcall BinkSetMemory(movie_allocate allocate, movie_release release)
{
    (void)allocate;
    (void)release;
    return 0;
}

void __stdcall function_3e0450(void *open, void *device) __asm__("?function_3e0450@@YGXPAX0@Z");
void __stdcall function_3e0450(void *open, void *device)
{
    (void)open;
    (void)device;
}

void *__stdcall function_3e3c90(void *device) __asm__("?function_3e3c90@@YGPAXPAX@Z");
void *__stdcall function_3e3c90(void *device)
{
    (void)device;
    return NULL;
}

void *__stdcall function_3e0af0(const char *name, unsigned long flags)
    __asm__("?function_3e0af0@@YGPAXPBDK@Z");
void *__stdcall function_3e0af0(const char *name, unsigned long flags)
{
    (void)name;
    (void)flags;
    return NULL;
}

int __stdcall function_3e2630(void *movie, unsigned long track, unsigned long *bins, unsigned long count)
    __asm__("?function_3e2630@@YGHPAXKPAKK@Z");
int __stdcall function_3e2630(void *movie, unsigned long track, unsigned long *bins, unsigned long count)
{
    (void)movie;
    (void)track;
    (void)bins;
    (void)count;
    return 0;
}

int __stdcall function_3e2680(void *movie, unsigned long track, unsigned long *bins,
                              long *volumes, unsigned long count)
    __asm__("?function_3e2680@@YGHPAXKPAKPAJK@Z");
int __stdcall function_3e2680(void *movie, unsigned long track, unsigned long *bins,
                              long *volumes, unsigned long count)
{
    (void)movie;
    (void)track;
    (void)bins;
    (void)volumes;
    (void)count;
    return 0;
}

int __stdcall function_3e2330(void *movie) __asm__("?function_3e2330@@YGHPAX@Z");
int __stdcall function_3e2330(void *movie)
{
    (void)movie;
    return 0;
}

int __stdcall function_3e2870(void *movie) __asm__("?function_3e2870@@YGHPAX@Z");
int __stdcall function_3e2870(void *movie)
{
    (void)movie;
    return 0;
}

void __stdcall function_3e2e50(void *movie) __asm__("?function_3e2e50@@YGXPAX@Z");
void __stdcall function_3e2e50(void *movie)
{
    (void)movie;
}

int __stdcall function_3e2830(void *movie, void *destination, long pitch, long height,
                              long x, long y, unsigned long flags)
    __asm__("?function_3e2830@@YGHPAX0JJJJK@Z");
int __stdcall function_3e2830(void *movie, void *destination, long pitch, long height,
                              long x, long y, unsigned long flags)
{
    (void)movie;
    (void)destination;
    (void)pitch;
    (void)height;
    (void)x;
    (void)y;
    (void)flags;
    return 0;
}

void __stdcall function_3e2ff0(void *movie) __asm__("?function_3e2ff0@@YGXPAX@Z");
void __stdcall function_3e2ff0(void *movie)
{
    (void)movie;
}
