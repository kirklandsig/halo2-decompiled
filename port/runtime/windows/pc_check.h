/* port/runtime/windows/pc_check.h: what the files of check-pc.exe share (pc_check.c has the program and says what it
   does): the system's calls, how a part tells its results, and questions about names, folders and Windows's settings. */

#ifndef PORT_WINDOWS_PC_CHECK_H
#define PORT_WINDOWS_PC_CHECK_H

#include "../host_windows.h"
#include "../host_settings.h"

#define PORT_IMPORT __declspec(dllimport)

typedef unsigned short port_wide;

/* ---- the system's calls (kernel32.dll, ntdll.dll; none is a name the game
   uses, host_windows.h) ---- */

struct port_version
{
	unsigned long size, major, minor, build, platform;
	port_wide words[128];
};

PORT_IMPORT int __stdcall PeekNamedPipe(void *pipe, void *data, unsigned long size, unsigned long *got,
	unsigned long *there, unsigned long *left);
PORT_IMPORT unsigned long __stdcall GetModuleFileNameW(void *module, port_wide *name, unsigned long size);
PORT_IMPORT int __stdcall MultiByteToWideChar(unsigned int code_page, unsigned long flags, const char *from, int from_size,
	port_wide *to, int to_size);
PORT_IMPORT int __stdcall WideCharToMultiByte(unsigned int code_page, unsigned long flags, const port_wide *from,
	int from_size, char *to, int to_size, const char *instead, int *lost);
PORT_IMPORT int __stdcall TerminateProcess(void *process, unsigned int status);
PORT_IMPORT void *__stdcall GetCurrentProcess(void);
PORT_IMPORT int __stdcall GetVolumePathNameW(const port_wide *path, port_wide *volume, unsigned long size);
PORT_IMPORT int __stdcall GetVolumeInformationW(const port_wide *volume, port_wide *label, unsigned long label_size,
	unsigned long *serial, unsigned long *longest, unsigned long *flags, port_wide *kind, unsigned long kind_size);
PORT_IMPORT unsigned int __stdcall GetDriveTypeW(const port_wide *volume);
PORT_IMPORT unsigned long __stdcall GetFileAttributesW(const port_wide *path);
PORT_IMPORT unsigned int __stdcall GetACP(void);
PORT_IMPORT int __stdcall SetConsoleOutputCP(unsigned int code_page);
PORT_IMPORT int __stdcall IsWow64Process(void *process, int *answer);
PORT_IMPORT int __stdcall GetComputerNameW(port_wide *name, unsigned long *size);
PORT_IMPORT unsigned long __stdcall GetConsoleProcessList(unsigned long *list, unsigned long size);
PORT_IMPORT int __stdcall FlushConsoleInputBuffer(void *console);
PORT_IMPORT int __stdcall IsProcessorFeaturePresent(unsigned long feature);
PORT_IMPORT long __stdcall NtClose(void *handle);
PORT_IMPORT unsigned long __stdcall RtlGetLastWin32Error(void);

intptr_t __cdecl _get_osfhandle(int file);
/* PORT_O_BINARY in _pipe's mode: the bytes go through as they are */
#define PORT_O_BINARY 0x8000
int __cdecl _pipe(int *ends, unsigned int size, int mode);
int __cdecl _putenv(const char *setting);
struct port_file_times
{
	int64_t read, written;
};
int __cdecl _futime64(int file, struct port_file_times *times);

#define UTF_8 65001u
#define STILL_RUNNING 259
#define NOT_THERE 0xffffffffu
/* a new process's console has no window */
#define NO_WINDOW 0x08000000

/* ---- results (pc_check_base.c) ---- */

/* Exit statuses of a part that ended itself by TerminateProcess.
   STATUS_TOO_LONG: its time was over (watch in pc_check.c).
   STATUS_LET_GO: a helper part ended as planned (part_lock_holder), or
   waited in vain for Ctrl+C to end it (part_break_self). */
#define STATUS_TOO_LONG 75
#define STATUS_LET_GO 76

#define PASSED 'P'
#define FAILED 'F'
#define TO_KNOW 'N'
#define NOT_CHECKED 'S'
/* no line of the text: the number of an item of by-hand.txt, the list of
   what a person looks at, that has nothing to show on this PC */
#define NEEDLESS 'B'
/* no line of its own: this start of the part found a place of the game's
   memory taken, and the program started again: how many times, and by
   what */
#define AGAIN 'A'
/* words with the names of the player's folders in them: at the end of the
   window unless --report is used, and never in the text file */
#define ALOUD 'W'

/* a result's line starts with this, so a library that prints does not make
   one */
#define RESULT_MARK "pc-check:"

/* a part's result, on its pipe */
void result(char kind, const char *format, ...) __attribute__((format(printf, 2, 3)));
/* reports that an item of by-hand.txt has nothing to show on this PC (NEEDLESS) */
void needless(int item);
/* whether the test has put something in the place of a part of this PC */
int stands_in(const char *word);
long milliseconds_since(const struct timespec *start);
void pause_ms(long milliseconds);

/* Runs a part in its own process and collects its output in text (pc_check.c).
   Returns 0 with the process's exit status, including STATUS_TOO_LONG if
   the part's own timer ends it. Returns 1 if the parent still has no exit
   status after seconds plus 10 more seconds, or -1 if it cannot start the part. */
int run_part(const char *name, char *text, size_t size, unsigned long *status, int seconds);

/* Fills START for a new process (CreateProcessW) with three files of this one as its standard input, output and errors,
   and lets it inherit them (pc_check.c). -1 stands for a file that the process does not get. */
struct port_start_up;
void prepare_handles(struct port_start_up *start, int input, int output, int errors);

/* ---- names from outside (pc_check_base.c) ---- */

void narrow(char *to, size_t size, const port_wide *from);
char lower(char c);
int holds(const char *text, const char *name);
/* a name as the text file may hold it, or the words for one left out */
const char *outside_words(char *to, size_t size, const char *from);

/* ---- folders (pc_check_base.c) ---- */

#define PATH_ROOM 1200

int own_folder(char *folder, size_t size);
/* Finds the game's program beside this one. Returns 1 and puts its path in
   image on success. Returns 0 if there is no such program or -1 if the
   program's folder cannot be found or opened. Both leave image empty. */
int find_image(char *image, size_t size);
int is_folder(const char *path);
int is_file(const char *path);
/* a file's attributes as Windows gives them, or NOT_THERE; and whether such
   attributes say that Windows may have to fetch the file from the net */
unsigned long attributes(const char *path);
int on_the_net(unsigned long marks);

/* saves_folder writes the path for saves, settings and map copies.
   It follows the launcher's rule and then the runtime's (port/runtime/paths.c).
   It returns SAVES_NAMED for HALO2_PORT_ROOT, SAVES_BESIDE for the drives
   folder beside the program or SAVES_USERS for the runtime's default folder,
   in that order of preference. The default is halo2-port under the user's local
   application data folder or, if that is unavailable, under the program folder
   or the current folder. It returns -1 if it cannot get the
   path, fit it in the buffer or represent its characters. */
enum { SAVES_NAMED, SAVES_BESIDE, SAVES_USERS };
int saves_folder(char *folder, size_t size);
const char *saves_words(int kind);
/* the copy of the game's files written down beside the saves: 1, or 0 when there is none */
int remembered_copy(char *folder, size_t size);

/* The player's settings file (port/runtime/settings.c): its selected path,
   even if the file does not exist, or "" if no path is selected;
   the number of complaints about individual lines or the whole file; and
   whether a settings.txt that the game does not read lies beside the program. */
const char *__cdecl port_settings_file(void);
unsigned __cdecl port_settings_unusable(void);
int __cdecl port_settings_beside(void);

/* ---- Windows's settings (pc_check_base.c) ---- */

#define SETTING_ROOM 2048
/* Reads a value of the registry as text. Returns 1 on success or 0 on failure.
   OF_PC chooses the PC's keys, 0 the user's. If NAME is NULL, it reads
   the value at INDEX. An indexed value too large for the registry buffer
   returns 1 with empty text so the caller can continue to the next value.
   The key stays open between calls and is known by the pointer KEY and OF_PC.
   Use a separate string for each key and never change it. */
int setting_at(int of_pc, const char *key, const char *name, unsigned long index, char *text, size_t size);

/* ---- the parts of check-pc.exe ---- */

void part_system(void);
void part_memory(void);
void part_program(void);
void part_start(void);
void part_last(void);
void part_data(void);
void part_drives(void);
void part_lock(void);
void part_clock(void);
void part_break(void);
void part_graphics(void);
void part_sound(void);
void part_music(void);
void part_microphone(void);
void part_gamepads(void);
void part_keyboards(void);
void part_network(void);
void part_displays(void);
void part_lock_holder(void);
void part_break_self(void);

#endif
