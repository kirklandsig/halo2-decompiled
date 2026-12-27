/* port/macos/host/crt.c: the C library's functions the game calls, under host_ names (build_host.py hands them to the
   image). Built with the second pass (pass/host_bias.cpp), so that the game's addresses get the window's base. A FILE *
   does not fit in the game's 4 bytes, so the game is given a number for each. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "window.h"

void *host_malloc(unsigned size) { return window_alloc(size, 0); }
void *host_calloc(unsigned count, unsigned size) { return window_alloc((size_t)count * size, 1); }
void host_free(void *block) { window_free(block); }
int host_atoi(const char *text) { return atoi(text); }
void host_exit(int status) { exit(status); }
void host__exit(int status) { _exit(status); }
int host_write(int file, const void *bytes, unsigned size) { return (int)write(file, bytes, size); }
/* the game's time_t has 32 bits */
int host_time(int *out)
{
    int now = (int)time(NULL);
    if (out)
        *out = now;
    return now;
}

/* ---- files ---- */

#define FILES 64
static FILE *files[FILES]; /* the open ones; the game's number is one more than the place */

/* the number for a file just opened; 0, and the file is closed, when all are given */
static int register_open_file(FILE *file)
{
    for (int i = 0; file && i < FILES; ++i)
        if (__sync_bool_compare_and_swap(&files[i], NULL, file))
            return i + 1;
    if (file)
        fclose(file);
    return 0;
}
/* NULL for a number that no open file has */
static FILE *file_of(int n) { return n > 0 && n <= FILES ? files[n - 1] : NULL; }

/* port/compat/msvc_runtime.c's */
FILE *port_fopen(const char *name, const char *mode);
int port_fseek(FILE *file, int offset, int from);
int port_values_fscanf(FILE *file, const char *format, unsigned values);

int host_port_fopen(const char *name, const char *mode) { return register_open_file(port_fopen(name, mode)); }
int host_port_fseek(int n, int offset, int from)
{
    FILE *file = file_of(n);
    return file ? port_fseek(file, offset, from) : -1;
}
int host_port_values_fscanf(int n, const char *format, unsigned values)
{
    FILE *file = file_of(n);
    return file ? port_values_fscanf(file, format, values) : -1;
}
int host_fclose(int n)
{
    FILE *file = file_of(n);
    if (!file)
        return -1;
    files[n - 1] = NULL;
    return fclose(file);
}
int host_fflush(int n)
{
    if (!n)
        return fflush(NULL); /* flush every open output stream */
    FILE *file = file_of(n);
    return file ? fflush(file) : -1;
}
char *host_fgets(char *to, int size, int n)
{
    FILE *file = file_of(n);
    return file && fgets(to, size, file) ? to : NULL;
}
unsigned host_fread(void *to, unsigned size, unsigned count, int n)
{
    FILE *file = file_of(n);
    return file ? (unsigned)fread(to, size, count, file) : 0;
}
unsigned host_fwrite(const void *from, unsigned size, unsigned count, int n)
{
    FILE *file = file_of(n);
    return file ? (unsigned)fwrite(from, size, count, file) : 0;
}
int host_ftell(int n)
{
    FILE *file = file_of(n);
    return file ? (int)ftell(file) : -1;
}
