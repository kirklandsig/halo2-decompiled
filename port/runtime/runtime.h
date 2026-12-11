/* port/runtime/runtime.h: what the runtime's own files share (host code
   only, never included by a game file): the export macro that gives each
   call the game's symbol and calling convention, the handle table, the
   last-error helpers and the console-path mapping.

   The runtime includes the platform layer's system headers, so every call
   it defines is checked against the declaration the game is compiled with:
   PORT_EXPORT declares port_<name> with the type of the header's <name>
   (calling convention included) under the game's symbol, and the
   definition that follows must agree with it. */
#ifndef PORT_RUNTIME_H
#define PORT_RUNTIME_H

#include <stddef.h>
#include <stdint.h>

#include "system_types.h"
#include "system_threads.h"
#include "system_memory.h"
#include "system_files.h"
#include "system_settings.h"
#include "system_input.h"

/* PORT_EXPORT(Name, "_Name@N"): the game's objects (Microsoft ABI) call a
   standard-call C function by its Microsoft name: an underscore, the name,
   @ and the bytes of arguments. The host's linker sees that spelling as an
   ordinary symbol, so the runtime's function takes it as its assembler
   name. */
#define PORT_EXPORT(name, symbol) __typeof__(name) port_##name __asm__(symbol)

/* calls the game declares itself (with its own types), not the platform
   headers: unknown_2da0d0.cpp (the performance counter) and
   debug_writer_2d7c00.cpp (debug output) */
int __stdcall QueryPerformanceCounter(long long *count);
int __stdcall QueryPerformanceFrequency(long long *frequency);
void __stdcall OutputDebugStringA(char const *text);
/* unknown_249fa3.cpp */
unsigned long __stdcall XGetAutoLogonFlag(void);

/* ---- errors (errors.c) ---- */

/* a failure the game's code does not tell apart: the port's own code, bit
   29 set with the host's errno in the low bits, so a log shows the cause */
#define PORT_ERROR_HOST(e) (0x20000000u | (DWORD)(e))
/* errors the runtime returns that no game function compares against
   (port's own values) */
#define PORT_ERROR_INVALID_HANDLE PORT_ERROR_HOST(9)       /* EBADF */
#define PORT_ERROR_INVALID_PARAMETER PORT_ERROR_HOST(22)   /* EINVAL */
#define PORT_ERROR_NOT_ENOUGH_MEMORY PORT_ERROR_HOST(12)   /* ENOMEM */
#define PORT_ERROR_ALREADY_EXISTS PORT_ERROR_HOST(17)      /* EEXIST */
#define PORT_ERROR_TOO_MANY_POSTS PORT_ERROR_HOST(75)      /* EOVERFLOW */

void port_set_error(DWORD error);
/* the console error for a host errno; directory_exists says whether the
   path's directory exists, which splits "file" from "path not found" */
DWORD port_error_from_errno(int e, int directory_exists);

/* ---- handles (handles.c) ---- */

enum port_handle_kind
{
	PORT_HANDLE_FREE = 0,
	PORT_HANDLE_FILE,
	PORT_HANDLE_FIND,
	PORT_HANDLE_MUTEX,
	PORT_HANDLE_SEMAPHORE,
	PORT_HANDLE_THREAD,
	PORT_HANDLE_SIGNATURE,
	PORT_HANDLE_SAVE_FIND,
	PORT_HANDLE_CONTENT_FIND,
	PORT_HANDLE_DEVICE
};

/* a new handle for an object; close runs when the last CloseHandle (or the
   kind's own close call) frees it. NULL when the table is full. */
HANDLE port_handle_new(enum port_handle_kind kind, void *object, void (*close)(void *object));
/* the object behind a handle of that kind, or NULL (last error set) */
void *port_handle_object(HANDLE handle, enum port_handle_kind kind);
/* the object and kind behind a handle, without setting the last error
   (PORT_HANDLE_FREE for a bad one) */
void *port_handle_lookup(HANDLE handle, enum port_handle_kind *kind);
/* frees a handle of any kind; FALSE (last error set) for a bad one */
BOOL port_handle_close(HANDLE handle);
/* frees a handle only if it is of that kind */
BOOL port_handle_close_kind(HANDLE handle, enum port_handle_kind kind);

/* ---- console paths (paths.c) ---- */

/* the host path for a console path ("d:\maps\x.map" and the like), each
   component matched without regard to case where the host has one; 0 on
   success, -1 when it does not fit (last error set) */
int port_host_path(const char *console_path, char *host_path, size_t size);
/* whether a host path's directory exists (for the not-found split) */
int port_parent_exists(const char *host_path);

/* ---- searches (files.c), shared with the saved-game search
   (console.c) ---- */

/* a search of a console pattern ("u:\\*" and the like), with its first
   name; NULL (last error set) when the folder is missing or nothing
   matches */
void *port_find_open(const char *console_pattern, WIN32_FIND_DATA *data);
/* the next name; FALSE with ERROR_NO_MORE_FILES at the end */
BOOL port_find_continue(void *find, WIN32_FIND_DATA *data);
/* the host folder a search lists */
const char *port_find_folder(void *find);
void port_find_free(void *find);

/* ---- gamepads (input.c): what a host input backend calls (cdecl) ---- */

/* a gamepad plugged into port 0-3, or taken out (the game sees it as an
   insertion or removal at its next XGetDeviceChanges) */
void port_gamepad_connect(int port);
void port_gamepad_disconnect(int port);
/* a gamepad's state: the game's eight button bits, its eight analog
   buttons and the four stick axes (function_124c00 reads them) */
void port_gamepad_set_state(int port, WORD buttons, const BYTE analog[8], short left_x, short left_y, short right_x, short right_y);
/* the motor speeds the game last asked for (function_124ee0) */
void port_gamepad_rumble(int port, WORD *left, WORD *right);

/* ---- time (times.c) ---- */

/* the host's time now, as a console file time (100 ns since 1601) */
uint64_t port_file_time_now(void);
/* a host time (seconds and nanoseconds since 1970) as a file time */
uint64_t port_file_time_from_unix(int64_t seconds, long nanoseconds);
void port_file_time_store(FILETIME *time, uint64_t value);

#endif
