/* port/runtime/host_windows_files.h: what the three files about files and
   folders on Windows share: a failure's meaning (host_windows_names.c), what
   the system says of a file (host_windows_files.c), and the calls and words
   that two of them use. host_windows_folders.c is the third. */
#ifndef PORT_HOST_WINDOWS_FILES_H
#define PORT_HOST_WINDOWS_FILES_H

#include "host_windows_calls.h"

/* ---- failures (host_windows_names.c) ---- */

/* the system's errors that the calls below ask for (port_errno_from has more) */
#define PORT_NO_FILE 2ul
#define PORT_NO_FOLDER 3ul
#define PORT_DENIED 5ul /* no right to it, a file marked read-only, or a name whose file is not gone yet */
#define PORT_HELD 32ul /* another program has it open and does not share it */
#define PORT_PART_HELD 33ul
#define PORT_FOLDER_NOT_EMPTY 145ul
#define PORT_THERE_ALREADY 183ul
#define PORT_NOT_A_FOLDER 267ul
#define PORT_MAPPED 1224ul /* another program has it mapped, so it cannot be cut */

/* three more of the layer's own, in numbers the system does not use: a name
   whose file is deleted and not gone yet (port_name_error), access denied
   with a folder at the new name, and a rename that has to move the old
   file aside (port_rename_once) */
#define PORT_NAME_GOING 0x20000056ul
#define PORT_NAME_IS_FOLDER 0x20000010ul
#define PORT_NAME_ASIDE 0x20000011ul

/* Sets errno to the C library's number for this error of the system, and returns -1. */
int port_fails_with(unsigned long error);

/* Returns the system's error for the last call that failed. Returns
   PORT_NAME_GOING in place of PORT_DENIED if the name's file is deleted and not
   gone yet ("Names on their way out" in host_windows_names.c; the system's
   status for it is 0xc0000056). */
unsigned long port_name_error(void);

/* what a failed call wanted with its name, for port_try_again */
enum port_name_use
{
	PORT_NAME_FOUND, /* a file that is there */
	PORT_NAME_MADE,  /* the name for something new */
	PORT_NAME_TAKEN  /* the name taken away, or given to another file */
};

/* Waits and returns 1 if a failed call is worth another try. Returns 0 at
   once if it is not, or if the tries are used up. *tries counts the waits;
   the caller starts it at 0.
   Another try is worth it if another program holds the file, or if the call
   wants the name itself (PORT_NAME_MADE or PORT_NAME_TAKEN) and its old file
   is on its way out. For a call that takes a name away, access denied and a
   folder not empty are worth it too, since another program may hold the
   name: a file deleted while another program has it open keeps its name
   until it is closed, on a file system without POSIX's delete. */
int port_try_again(unsigned long error, int *tries, enum port_name_use use);

static inline int port_separator(unsigned short c)
{
	return c == '/' || c == '\\';
}

/* Return the byte offset to test for a trailing slash or backslash, or 0
   for an empty path. On double-byte code pages test the first byte of the
   last character because its second byte can look like a backslash. In
   UTF-8 a continuation byte cannot match either separator, so test the last byte. */
size_t port_last_letter(const char *path);

/* Takes the separators off a path's end, but for the one that names a whole disk (host_windows_names.c). */
void port_drop_last_separators(char *path);

/* ---- what the system says of a file ---- */

/* a file's attributes, times and size by its name (WIN32_FILE_ATTRIBUTE_DATA,
   36 bytes). Each time is two words, the low one first, since the system
   aligns the block to 4 bytes */
struct port_file_data
{
	unsigned long attributes;
	unsigned long creation[2], access[2], write[2];
	unsigned long size_high, size_low;
};
PORT_IMPORT int __stdcall GetFileAttributesExW(const unsigned short *path, int level, struct port_file_data *data);
/* the same of an open file or folder, and which one it is
   (BY_HANDLE_FILE_INFORMATION, 52 bytes): its disk's number and its own on
   that disk, in two halves */
struct port_open_file_data
{
	unsigned long attributes;
	unsigned long creation[2], access[2], write[2];
	unsigned long disk;
	unsigned long size_high, size_low;
	unsigned long names; /* how many it has */
	unsigned long number_high, number_low;
};
PORT_IMPORT int __stdcall GetFileInformationByHandle(void *file, struct port_open_file_data *data);
#define PORT_FILE_READ_ONLY 0x1ul  /* FILE_ATTRIBUTE_READONLY */
#define PORT_FILE_IS_FOLDER 0x10ul /* FILE_ATTRIBUTE_DIRECTORY */
#define PORT_FILE_IS_MARKED 0x400ul /* FILE_ATTRIBUTE_REPARSE_POINT: a link, or a synced folder's file (port_is_link) */

/* Return true if Windows supplied the status of the file or folder this path leads to. */
int port_query_file_data(const unsigned short *wide, struct port_open_file_data *data);

/* ---- words and calls of two of the files ---- */

PORT_IMPORT int __stdcall SetFileAttributesW(const unsigned short *path, unsigned long attributes);
/* Arguments of CreateFileW: the right to delete, and opening a file that is
   there or making it */
#define PORT_ACCESS_DELETE 0x00010000ul
#define PORT_OPEN_ALWAYS 4ul

/* Gives the C library's handle for one of the system's. PORT_O_BINARY is its
   flag for bytes as they are. */
int __cdecl _open_osfhandle(intptr_t file, int flags);
#define PORT_O_BINARY 0x8000

#endif
