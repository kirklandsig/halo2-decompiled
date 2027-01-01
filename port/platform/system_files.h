/* port: files, directories, file searches, saved games, downloaded content
   and save signatures of the console's system services, as the game calls
   them. Part of the platform layer's xtl.h; port/runtime has the calls.

   Values and field offsets were read from the game's own compiled code:
   file_ref_open (access, sharing, attribute and flag words, the error
   switch), async_open_queue_task (creation dispositions, no-buffering), file_ref_seek
   and file_ref_open (seek methods), file_search_next (search data),
   file_ref_modified_time and file_ref_size (attribute data), saved_game_storage_list_files
   (saved-game search data), content_item_from_find_data (content search
   data) and global_preferences_write_if_changed (signature flag). */
#ifndef PORT_SYSTEM_FILES_H
#define PORT_SYSTEM_FILES_H

#include "system_types.h"

/* access */
#define GENERIC_READ 0x80000000
#define GENERIC_WRITE 0x40000000

/* sharing */
#define FILE_SHARE_READ 0x00000001

/* creation dispositions */
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define TRUNCATE_EXISTING 5

/* attributes and flags */
#define FILE_ATTRIBUTE_DIRECTORY 0x00000010
#define FILE_ATTRIBUTE_NORMAL 0x00000080
#define FILE_ATTRIBUTE_TEMPORARY 0x00000100
#define FILE_FLAG_DELETE_ON_CLOSE 0x04000000
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000
#define FILE_FLAG_RANDOM_ACCESS 0x10000000
#define FILE_FLAG_NO_BUFFERING 0x20000000

/* seeking */
#define FILE_BEGIN 0
#define FILE_END 2
#define INVALID_SET_FILE_POINTER ((DWORD)-1)
#define INVALID_FILE_SIZE ((DWORD)-1)           /* file_copy_open: cmp eax, -1 */

/* the attribute query's one level */
enum port_file_info_level
{
	GetFileExInfoStandard = 0
};

/* a file's attributes: last write time at +0x14, size (low half) at +0x20 */
typedef struct port_file_attribute_data
{
	DWORD dwFileAttributes;
	BYTE port_unused04[0x10];
	FILETIME ftLastWriteTime;
	DWORD port_unused1c;
	DWORD nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA;

/* one search result: attributes at +0, last write time at +0x14, the name
   at +0x2c; 0x140 bytes in all (a saved-game search result's directory
   follows it at +0x140, and file_search_list_files's 0x388-byte search state holds
   it at +0x248) */
typedef struct port_find_data
{
	DWORD dwFileAttributes;
	BYTE port_unused04[0x10];
	FILETIME ftLastWriteTime;
	BYTE port_unused1c[0x10];
	char cFileName[MAX_PATH];
	BYTE port_unused130[0x10];
} WIN32_FIND_DATA;

/* saved games: the search data first, the save's directory at +0x140, its
   display name at +0x244 (saved_game_storage_list_files has 0x104 bytes of stack for the
   name before its next local) */
typedef struct port_game_find_data
{
	WIN32_FIND_DATA wfd;
	char szSaveGameDirectory[MAX_PATH];
	WCHAR szSaveGameName[0x104 / 2];
} XGAME_FIND_DATA;

/* downloaded content: its directory at +0x14c, its display name at +0x250 */
#define MAX_CONTENT_DISPLAY_NAME 128
typedef struct port_content_find_data
{
	BYTE port_unused00[0x14c];
	char szContentDirectory[MAX_PATH];
	WCHAR szDisplayName[MAX_CONTENT_DISPLAY_NAME];
} XCONTENT_FIND_DATA;

/* save signatures: 20 bytes (the game's preferences put their version
   at 0x14, right after the signature) */
#define XCALCSIG_FLAG_NON_ROAMABLE 0x00000001
typedef struct port_signature
{
	BYTE port_bytes[20];
} XCALCSIG_SIGNATURE;

#ifdef __cplusplus
extern "C" {
#endif

/* Files. A BOOL result is TRUE on success. On failure CreateFileA returns
   INVALID_HANDLE_VALUE, SetFilePointer INVALID_SET_FILE_POINTER, GetFileSize
   INVALID_FILE_SIZE and GetFileAttributesA 0xffffffff. GetLastError then has
   the reason. At EOF ReadFile returns TRUE. It can fill with zeros
   up to a map copy's promised length.
   CloseHandle (system_threads.h) closes a file.
   The port ignores sharing, and SetFileAttributesA only checks existence. */
HANDLE WINAPI CreateFileA(const char *path, DWORD access, DWORD share_mode, void *security,
	DWORD creation_disposition, DWORD flags, HANDLE template_file);
#define CreateFile CreateFileA                  /* the game's build calls CreateFileA for it */
BOOL WINAPI ReadFile(HANDLE file, void *buffer, DWORD size, DWORD *bytes_read, void *overlapped);
BOOL WINAPI WriteFile(HANDLE file, const void *buffer, DWORD size, DWORD *bytes_written, void *overlapped);
DWORD WINAPI SetFilePointer(HANDLE file, LONG distance, LONG *distance_high, DWORD method);
BOOL WINAPI SetEndOfFile(HANDLE file);
DWORD WINAPI GetFileSize(HANDLE file, DWORD *size_high);
void WINAPI FlushFileBuffers(HANDLE file);
BOOL WINAPI DeleteFileA(const char *path);
DWORD WINAPI GetFileAttributesA(const char *path);
BOOL WINAPI SetFileAttributesA(const char *path, DWORD attributes);
BOOL WINAPI GetFileAttributesExA(const char *path, enum port_file_info_level level, void *information);

/* directories and drives */
BOOL WINAPI CreateDirectoryA(const char *path, void *security);
BOOL WINAPI RemoveDirectoryA(const char *path);
BOOL WINAPI GetDiskFreeSpaceExA(const char *root, ULARGE_INTEGER *available, ULARGE_INTEGER *total,
	ULARGE_INTEGER *free_bytes);
DWORD WINAPI XGetDiskClusterSize(const char *root);    /* the narrow-character form in the game's build */
void WINAPI XMountSecondaryUtilityDrive(void);

/* Searches. FindFirstFileA returns INVALID_HANDLE_VALUE if nothing matches.
   FindNextFileA returns FALSE when there is no further match.
   CloseHandle (system_threads.h) ends such a search, not XFindClose. */
HANDLE WINAPI FindFirstFileA(const char *pattern, WIN32_FIND_DATA *data);
BOOL WINAPI FindNextFileA(HANDLE find, WIN32_FIND_DATA *data);

/* Saved games. XCreateSaveGame writes the save's directory to path and
   returns ERROR_SUCCESS, or an error code. XFindFirstSaveGame returns
   INVALID_HANDLE_VALUE if there is no save. XFindClose ends a search for
   saved games and one for downloaded content. */
DWORD WINAPI XCreateSaveGame(const char *root, const WCHAR *name, DWORD creation_disposition, DWORD flags,
	char *path, UINT path_size);
void WINAPI XDeleteSaveGame(const char *root, const WCHAR *name);
HANDLE WINAPI XFindFirstSaveGame(const char *root, XGAME_FIND_DATA *data);
BOOL WINAPI XFindNextSaveGame(HANDLE find, XGAME_FIND_DATA *data);
void WINAPI XFindClose(HANDLE find);

/* downloaded content */
HANDLE WINAPI XFindFirstContent(const char *root, DWORD flags, XCONTENT_FIND_DATA *data);
BOOL WINAPI XFindNextContent(HANDLE find, XCONTENT_FIND_DATA *data);

/* Save signatures. Begin returns a handle, or INVALID_HANDLE_VALUE. Update
   adds data, and End writes the signature. Both return ERROR_SUCCESS or an
   error code. End closes the handle even with a NULL result. */
HANDLE WINAPI XCalculateSignatureBegin(DWORD flags);
DWORD WINAPI XCalculateSignatureUpdate(HANDLE signature, const BYTE *data, DWORD size);
DWORD WINAPI XCalculateSignatureEnd(HANDLE signature, XCALCSIG_SIGNATURE *result);

#ifdef __cplusplus
}
#endif

#endif
