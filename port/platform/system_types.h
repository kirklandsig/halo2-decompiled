/* port: the base integer, handle, string and time types, status codes and
   error codes of the console's system services, as the game's code uses them.
   Part of the platform layer's xtl.h.

   Every value here was read from the game's own compiled code (the game
   function that shows it is named beside it) or follows from how the game
   uses the name. */
#ifndef PORT_SYSTEM_TYPES_H
#define PORT_SYSTEM_TYPES_H

#include <stddef.h>
#include "game_address.h"

/* calling-convention words the game writes on its own declarations */
#ifndef WINAPI
#define WINAPI __stdcall
#endif
/* the WMA decoder's read callback is written with this; the build decorates
   it as a standard call (wma_codec_read_callback) */
#ifndef CALLBACK
#define CALLBACK __stdcall
#endif

/* the game's voice callback interface declares its methods with this:
   each is a virtual method returning HRESULT */
#ifndef STDMETHOD
#define STDMETHOD(method) virtual HRESULT __stdcall method
#endif

typedef void VOID;
typedef int BOOL;                     /* tested as a whole register (test eax, eax) */
typedef unsigned char BYTE;           /* mixed with the game's own byte */
typedef BYTE *PBYTE;
typedef unsigned short WORD;          /* mixed with the game's own word */
/* In 64-bit ARM code a long has eight bytes, on Linux and on the Mac. These words belong to
   the game, including when the host reads them through a pointer. */
#if defined(__aarch64__)
typedef unsigned int DWORD;
typedef int LONG;
typedef unsigned int SIZE_T;
typedef int HRESULT;
#else
typedef unsigned long DWORD;          /* the game passes its dword * where DWORD * is taken */
typedef long LONG;
typedef unsigned long SIZE_T;
typedef long HRESULT;
#endif
typedef unsigned int UINT;
typedef unsigned long long ULONGLONG; /* 8 bytes: the game compares it with 64-bit user ids */
typedef void *PVOID;
typedef void *LPVOID;
typedef void *HANDLE;                 /* the game stores handles in void * fields */
typedef unsigned short WCHAR;         /* the game passes its word strings where WCHAR ones are
                                         taken (saved-game names), as its own compiler allowed */

/* as breakable_surface_groups.cpp defines them without this header.
   FALSE is also CreateMutexA's initial owner in async_queue_start */
#ifndef FALSE
#define FALSE 0
#endif
#ifndef TRUE
#define TRUE 1
#endif

/* an unsigned 64-bit count (free disk space) */
typedef union port_ularge_integer
{
	ULONGLONG QuadPart;
} ULARGE_INTEGER;

/* a 64-bit time in two halves, the low one first: file_search_next copies
   +0 to its own low word and +4 to its high word; 8 bytes in the game's
   cache header (copy_time at 0x14c, the next field at 0x154) */
typedef struct port_filetime
{
	DWORD dwLowDateTime;
	DWORD dwHighDateTime;
} FILETIME;

/* a broken-down date and time, 16 bytes of words (local_time_get reads
   year +0, month +2, day +6, hour +8, minute +0xa and second +0xc) */
typedef struct port_systemtime
{
	WORD wYear;
	WORD wMonth;
	WORD wDayOfWeek;
	WORD wDay;
	WORD wHour;
	WORD wMinute;
	WORD wSecond;
	WORD wMilliseconds;
} SYSTEMTIME;

/* waits and handles */
#define INFINITE 0xFFFFFFFF                     /* async_task_node_allocate: push -1 */
#ifdef PORT_APP
#define INVALID_HANDLE_VALUE ((HANDLE)0xffffffffu) /* in an app's build (PORT_APP): -1 in the 4 bytes that the game has for a handle */
#else
#define INVALID_HANDLE_VALUE ((HANDLE)-1)       /* file_ref_open: cmp eax, -1 */
#endif

/* status codes */
#define S_OK ((HRESULT)0)                       /* c_voice_xhv::LocalChatDataReady: xor eax, eax */
#define E_NOTIMPL ((HRESULT)0x80004001L)        /* c_voice_xhv::SpeechRecognized */
#define E_FAIL ((HRESULT)0x80004005L)           /* online_message_block_send_friend_request */
#define SUCCEEDED(status) (((HRESULT)(status)) >= 0)
#define FAILED(status) (((HRESULT)(status)) < 0)

/* error codes, including those in file_ref_open's switch on GetLastError */
#define ERROR_SUCCESS 0
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_ACCESS_DENIED 5
#define ERROR_INVALID_DRIVE 15
#define ERROR_NO_MORE_FILES 18                  /* content_find_next: cmp eax, 0x12 */
#define ERROR_SHARING_VIOLATION 32
#define ERROR_HANDLE_EOF 38                     /* file_ref_read: push 0x26 */
#define ERROR_INVALID_NAME 123
#define ERROR_IO_PENDING 997                    /* input_send_rumble: cmp eax, 0x3e5 */

/* a compile-time check: player_slots_update.cpp checks a structure's size with
   it at file scope (a false check makes an array of size -1) */
#ifndef C_ASSERT
#define C_ASSERT(e) typedef char port_c_assert[(e) ? 1 : -1]
#endif

/* the longest path: content_item_from_find_data copies 0x104 characters */
#define MAX_PATH 260

#endif
