/* This header declares what the runtime's host files share. Game files
   never include it.

   Start at PORT_EXPORT to see how the game calls the runtime. The sections
   below cover errors and handles, paths and map packs, settings and drives,
   messages and logs, fixed memory addresses, files, gamepads and time.

   The runtime includes the platform layer's system headers. PORT_EXPORT
   declares port_<name> under the game's symbol with the type and calling
   convention of <name> in those headers. The compiler checks that the
   definition that follows agrees with the game's declaration. */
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

#include "host_paths.h"
#include "host_input.h"

/* PORT_EXPORT(Name, "_Name@N"): on x86 the game's objects (Microsoft ABI)
   call a standard-call C function by its Microsoft name: an underscore,
   the name, @ and the bytes of arguments. The runtime's function takes it
   as its assembler name. On ARM the name stays plain (compat/symbol_names.h).
   PORT_SYMBOL is the same for a function declared by hand. */
#include "../compat/symbol_names.h"
#define PORT_EXPORT(name, symbol) __typeof__(name) port_##name PORT_SYMBOL(name, symbol)

/* calls the game declares itself (with its own types), not the platform
   headers: physlib_processor_clock.cpp (the performance counter) and
   physlib_debug_writer.cpp (debug output) */
int __stdcall QueryPerformanceCounter(long long *count);
int __stdcall QueryPerformanceFrequency(long long *frequency);
void __stdcall OutputDebugStringA(char const *text);
/* profile_selection_callbacks.cpp */
unsigned long __stdcall XGetAutoLogonFlag(void);

/* ---- the processor's time stamp counter at the console's rate (clock_threads.c) ---- */

unsigned long long port_time_stamp(void);
/* After each rdtsc, the game's assembly calls port_time_stamp_in_place
   (port/compat/msvc.h) for the same count. This routine is written in assembly. */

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
#define PORT_ERROR_TOO_MANY_POSTS PORT_ERROR_HOST(75)      /* EOVERFLOW on Linux */

void port_set_error(DWORD error);
PORT_EXPORT(GetLastError, "_GetLastError@0");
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
	PORT_HANDLE_DEVICE,
	PORT_HANDLE_CLOSED /* closed while a call on it was under way (handles.c) */
};

/* a new handle for an object; close runs when CloseHandle (or the kind's
   own close call) frees it, or, when calls on the object are under way
   then, as the last of them drops it. NULL when the table is full. */
HANDLE port_handle_new(enum port_handle_kind kind, void *object, void (*close)(void *object));
/* the object behind a handle of that kind, or NULL (last error set); only
   for one that no close frees (input.c's gamepads, whose object is their
   seat number plus one) */
void *port_handle_object(HANDLE handle, enum port_handle_kind kind);
/* the same, and the object stays until port_handle_drop is called with the
   handle, once for each hold that gave an object, whoever closes it */
void *port_handle_hold(HANDLE handle, enum port_handle_kind kind);
/* a hold of an object of any kind, its kind in *kind (PORT_HANDLE_FREE, and
   nothing to drop, for a bad handle, without setting the last error) */
void *port_handle_hold_any(HANDLE handle, enum port_handle_kind *kind);
void port_handle_drop(HANDLE handle);
/* frees a handle of any kind; FALSE (last error set) for a bad one */
BOOL port_handle_close(HANDLE handle);
/* Closes a handle of the requested kind. PORT_HANDLE_FREE accepts any
   open kind. Returns TRUE on success or FALSE with the last error set
   for an invalid handle or a handle of the wrong kind. */
BOOL port_handle_close_kind(HANDLE handle, enum port_handle_kind kind);

/* ---- console paths (paths.c) ---- */

/* port_host_path is declared in host_paths.h, as a plain C call for the
   compiler layer's fopen. It gives the host path for a console path
   ("d:\maps\x.map" and the like), each component matched without regard
   to case where the host has one. May make the drive's folder.
   0 on success, -1 on failure (last error and errno set). */

/* whether a host path's directory exists (for the not-found split) */
int port_parent_exists(const char *host_path);
/* the drive a console path is on, as a small letter (d for a path without
   one, and for none at all) */
char port_path_drive(const char *console_path);
/* the folder the drives' folders are in when no setting names one of
   their own; -1 when it does not fit */
int port_root_folder(char *folder, size_t size);
/* cuts off the last part of a folder, 0 at the root or with no slash */
int port_folder_above(char *folder);
/* the host folder of a drive (a small letter), -1 when it does not fit */
int port_drive_folder(char drive, char *folder, size_t size);
/* makes a folder and those above it, where they are missing */
void port_make_folders(const char *folder);
#ifndef _WIN32
/* home, the program folder or "." in that order. -1 if it does not fit */
int port_home_path(char *folder, size_t size);
/* the folder the program is in; -1 when it cannot be told or does not fit
   (on Windows host_windows_folders.c has it) */
int port_host_program_folder(char *folder, size_t size);
#endif
/* Makes a drive's folder and those above it if needed.
   It skips creation for an explicitly named d: and during a data check.
   It also skips the last folder found for this drive. Its disk may be unplugged,
   and the game would write to an empty folder in its place.
   Returns 0 for that folder or one it finds now, else an errno value (drives.c). */
int port_drive_make(char drive, const char *folder);
/* a host folder as the player knows it, on Windows with backslashes (drives.c) */
void port_shown(const char *folder, char *shown, size_t size);

/* ---- map packs (map_packs.c) ---- */

/* Write the host path for a map pack folder or file into host_path.
   Return the number of characters at the start of console_path that
   this host path replaces. The port gives the game paths such as
   "t:\content\0001117d\x.map". Return 0 for other paths or if the
   host path does not fit. */
size_t port_map_pack_path(const char *console_path, char *host_path, size_t size);
/* where in that file it begins for the game: a pack can keep the patch.lvl of
   each of its maps in one file. 0 for any other path */
long port_map_pack_start(const char *console_path);
/* the contents of a map's patch.lvl where the port has made them, since no
   file of the pack has any that the game can read: a copy that the caller
   frees, its length in *SIZE. The game gets it in the place of the bytes of
   the file that port_map_pack_path gives. NULL, with 0 in *SIZE, where a
   file has the contents, for any other path and without memory for the copy */
unsigned char *port_map_pack_made(const char *console_path, size_t *size);

/* ---- the settings (settings.c; host_settings.h has the reading) ---- */

/* Reads the settings file and puts its values into the environment.
   Nonempty environment values take precedence unless HALO2_PORT_FILE_FIRST
   lists the name. The file also overrides "ask" for HALO2_PORT_DRIVE_D.
   On Windows the launcher calls this before starting the game
   (launch_windows.c). The game calls it again in windows/start.c.
   It writes nothing to disk and says nothing about the file. */
void PORT_HOST_CALL port_settings_load(void);
/* what of the file could not be used, once: a line each for the first 20,
   then a count of the rest */
void port_settings_say(void);
/* create or update the settings file at game start (drives.c)
   or when the Windows settings window asks for it */
void port_settings_start(void);

enum port_setting_from
{
	PORT_SETTING_USUAL,      /* the value built into the code */
	PORT_SETTING_START_FILE, /* a start file's choice: the settings file goes before it */
	PORT_SETTING_FILE,
	PORT_SETTING_ENVIRONMENT /* the player's own word: no line of the file changes it */
};
enum port_setting_from port_settings_from(const char *name);
/* the file's name, "" with none */
const char *port_settings_file(void);
/* how much of the file could not be used, lines or the whole file */
unsigned port_settings_unusable(void);
/* Whether a settings path was chosen and a different settings.txt lies
   beside the program. The player may write into the wrong one. */
int port_settings_beside(void);
/* List nonempty settings in table order up to GROUP_OUTSIDE. Skip
   defaults unless supplied by the file. Start *AT at 0. Return NULL
   past the last. VALUE uses the report rules in port_value_shown. */
const char *port_settings_differing(int *at, const char **value, enum port_setting_from *from);
/* a line for each of them on the standard error */
void port_settings_tell(void);
/* whether a file that goes to somebody else may have this value of a setting as it stands (the same rule) */
int port_setting_shown(const char *name, const char *value);
/* For Windows helpers (windows/saves_folder.c), the settings file's
   path, or NULL for the usual place. The Mac's stub returns NULL. */
const char *port_settings_place(void) __attribute__((weak));

/* ---- what is wrong with the drives, for the player (drives.c) ---- */

enum port_drive_use { PORT_DRIVE_READ, PORT_DRIVE_WRITE };

/* Report disk or folder faults on standard error for a failed call
   with errno e. Suppress repeats, but a lost drive can be reported
   again after recovery. Keep errno and the last error. */
void port_drive_fault(char drive, int e, enum port_drive_use use);
/* the same for a map pack's file that could not be opened or read. The packs are on t: for the game, and lie in folders of
   the player's own, or in that drive's */
void port_pack_file_fault(const char *host_path, int e);
/* Return 1 for a missing folder previously found for this drive or a disk
   failure reported for a present folder. With e zero only check the folder. */
int port_drive_lost(char drive, int e);
/* Return 1 if a read of the drive has failed in this run because the
   drive was away or failing. */
int port_drive_read_failed(char drive);
/* Test a drive the game writes to by writing and removing a small file.
   Return 0 if the test reports ENOENT or a disk error. Return 1 for
   other results. Skip the test and return 1 if the drive has not been
   used, the folder path cannot be determined or it does not match the
   last folder found for this drive. A successful trial on u: clears
   that drive's loss warnings.
   Use this only after a failure. The system may still answer requests
   for file names from memory after the disk is gone. */
int port_drive_answers(char drive);
/* Try to lock the folders again and report the return if a loss is pending.
   For d: report it only after a successful read confirms the return. */
void port_drive_back(char drive);
/* Explain a request for the console's page for making room for saves.
   Check the folder and report a shortage, a write problem or room now
   available. Zero blocks means too many saves. The caller handles exit. */
void port_drives_want_room(char drive, unsigned long blocks);
/* Count readable folders named with eight uppercase hex digits.
   Store the total size of their regular files in *bytes. Skip files whose
   size cannot be read. Return 0 for ENOENT or ENOTDIR on the drive
   folder, -1 for other errors reading it (save_folders.c). */
long port_saves_count(const char *folder, uint64_t *bytes);
/* whether the disks have the room that all copies of the maps may still take;
   1 also when the room cannot be told */
int port_copies_fit(void);
/* the look at the drives' folders as the game starts; ends the program when
   another copy of the game has them */
void port_drives_start(void);
/* At startup try to recover interrupted renames, reserve campaign space
   if there is room, remove bare save folders at least a day old and
   give the saves found distinct names (save_folders.c). */
void port_saves_start(void);
#ifndef _WIN32
/* Take a folder lock until released or the program ends. Return 1 on
   success, 0 for contention or an interrupted flock, -1 for other errors.
   On Windows see host_windows_folders.c. */
int port_host_folder_take(const char *folder, intptr_t *lock);
void port_host_folder_let_go(intptr_t lock);
/* what a folder is, whatever name it is given: 0, or -1 when the system
   does not say */
int port_host_folder_identity(const char *folder, uint64_t identity[2]);
/* this program's number in the system, for the names of the files it makes for itself */
unsigned long port_host_process_id(void);
#endif
/* Lock the folder for one game call. Return 1 on success, 0 to retry
   or -1 if the folder cannot be locked. Return 1 immediately if
   the program already holds the lock for its lifetime. After either kind
   of success, pass *lock to port_host_folder_unlock. It leaves a lifetime
   lock in place (drives.c). */
int port_host_folder_lock(const char *folder, intptr_t *lock);
void port_host_folder_unlock(intptr_t lock);

/* ---- the messages and the log (player.c, log_limit.c) ---- */

/* port_host_player_say (host_player.h) for a program that ends right after:
   on Windows the message window goes with the program, so the call waits
   until the player has closed it, ten minutes at most */
void port_player_say_end(const char *prefix, const char *text);
/* Watch the port's own log and trim it past HALO2_PORT_LOG_MB unless
   the limit is zero (log_limit.c). On Linux this includes standard
   error redirected to the same file as log.txt. */
void port_log_watch(void);
/* Log nonempty HALO2_PORT_ and PORT_ONLINE_ settings with names under
   64 bytes except HALO2_PORT_START_AGAIN and HALO2_PORT_FILE_FIRST.
   Filter values with port_setting_shown. Count any that do not fit
   on the line (player.c). */
void port_player_settings(void);
/* Stop new cuts and wait up to two seconds for one in progress.
   The fault handler and Windows shutdown reports proceed even if
   the wait expires. */
void port_log_settle(void);

/* When the disk returns (drives.c), reopen the runtime log at the end
   so new lines follow the existing ones. Does nothing without such
   a log, nor on Windows (player.c) */
void port_player_log_back(void);

#ifndef _WIN32
/* ---- a start with no terminal (player.c), Linux's alone ---- */

/* After loading settings, fill closed streams with the null device and
   ignore SIGPIPE if still at its default. Try to buffer unread errors
   when logging is enabled, the root is known and no data check is running. */
void port_player_start(void);
/* Before port_player_start, try to run the neighboring play.sh when
   HALO2_PORT_DRIVE_D is empty or unset (start_beside.c). On success
   the script takes over with the original streams. */
void port_start_beside(int argc, char **argv, char **envp);
/* Try to move buffered lines to the log and redirect standard error at
   game start or for a message. A later call can retry a failed move. */
void port_player_keep(void);
/* After handling the crash report, try to show one message if the
   port keeps the log and a desktop is available. */
void port_player_crashed(void);
/* whether make-report.sh was readable beside the program at startup
   (linux/folder.py puts it there). Any handler may ask */
int port_player_has_report(void);
#endif

/* ---- the fixed places (memory.c, places_linux.c, places_windows.c; host_memory.h) ---- */

/* room for the words on what sits in a place */
#define PORT_PLACE_HOLDER 96
/* Linux counts restarts across execve calls. Windows counts new processes
   created by the original process. */
#define PORT_AGAIN_MOST 20
/* what a start of the program leaves the next one it makes: how many there
   were and what sat in the way of the first, "1 the library NAME sits
   there" */
#define PORT_AGAIN_SETTING "HALO2_PORT_START_AGAIN"
/* Read and remove a nonempty setting. Return 1 then, 0 for absent or empty. */
int port_places_before(void);
/* Holds each fixed place that is not held yet and returns how many are
   lacking. given: the program that started this one may have held them for
   it already, so that is looked at first (Windows only) */
int port_places_hold(int given);
/* Record how many Windows retries failed and what blocked the first
   start. The count can be zero. port_host_places_again (host_memory.h)
   gives both. */
void port_places_tried(int count, const char *holder);
#ifdef _WIN32
/* whether a range is a reservation of its own, whole */
int port_host_pages_given(const void *start, size_t length);
/* the start-up's step (windows/start.c): the places held, by a new start
   of the program where that is what it takes */
void __cdecl port_windows_places(void);
#else
/* Holds the places at the program's start. When one is lacking it starts the
   program again with argv, and the call does not come back. It returns when
   all are held or no new start can be made. holder has PORT_PLACE_HOLDER
   bytes: what sat in the way of the first start, written here when it is
   still empty */
void port_linux_places(char **argv, char *holder);
#endif

/* ---- files being written when the program ends (files.c) ---- */

/* waits a few seconds at most for writes to finish, allowing new ones for
   up to a second before shutting other writers out: an exit-time function,
   and on Linux called before an interrupt with the default action */
void port_files_finish(void);
/* the close call of a file's handle (port_handle_new): finishes the writes,
   closes the host's file and frees the object */
void port_file_close(void *object);
#ifdef PORT_APP
/* the same for a file that is still open when the app stops the game: an
   unfinished save in a separate file is discarded, and the one before stays */
void port_file_abort(void *object);
#endif
/* Mark the start and end of a write that shutdown should wait for.
   Call port_writing_begin before taking any lock but the file's own
   because it may never return. Pass the same save value to both calls. Use 1 for
   a save file or folder because another file of the save may follow.
   Host code can check for a pause in saving with port_host_saves_rest
   (host_paths.h). */
void port_writing_begin(int save);
void port_writing_end(int save);

/* Takes a mark against writing off a file or a save's folder: 1, or 0 where it
   had none or keeps it (files.c). The game's settings, its copies of the maps,
   its saves and its log can all have one once they came back from a backup or
   a disc, though the game wrote them itself. */
int port_make_writable(const char *host_path);

/* a file's attributes for the game: a folder's or a normal file's */
DWORD port_attributes_of(int is_folder);

/* ---- gamepads (input.c, gamepad_evdev.c, gamepad_windows.c,
   gamepad_script.c) ---- */

/* the hooks a host input backend calls are in host_input.h; the runtime's
   own backend starts with XInitDevices: the event devices on Linux, the
   system's gamepad library on Windows */
void port_evdev_start(void);
void port_windows_gamepads_start(void);
/* gamepad_reports.c reads gamepads directly from their device reports
   when the Windows gamepad library does not provide them. Windows can
   also present the same pad through both routes. gamepad_windows.c calls
   these five functions. The two that send are in gamepad_reports_send.c.

   port_report_pads_search looks for new pads. Pass the same library as
   to port_host_other_gamepads (host_windows.h).
   port_report_pads_away returns 1 if a pad that had a port is pulled out
   or switched off.
   port_report_pads_beside records whether any library pads are in play
   and when the newest arrived, in milliseconds on the steady clock.
   port_report_pads_send sends startup commands and the requested motor
   speeds when they change or need to be sent again.
   port_report_pads_off ends normal sending and tries to stop the motors.
   It waits only briefly for the lock so it can run after a crash. */
void port_report_pads_search(void *library);
int port_report_pads_away(void);
void port_report_pads_beside(int others_play, long long newest);
void port_report_pads_send(void);
void port_report_pads_off(void);
/* whether input shutdown has begun, even if the motors have yet to stop
   (input.c) */
int port_gamepad_ending(void);
/* gamepad_reports_twice.c compares a pad's own reports with the library's.
   Find a playing pad with similar sticks and a press at or after since
   (steady clock milliseconds). Return its number and put its last press time
   in *when. If no pad matches, return -1 without changing *when. */
int port_windows_gamepad_like(const short stick[4], long long since, long long *when);
/* The current press count of a pad found by port_windows_gamepad_like. */
unsigned port_windows_gamepad_presses(int number);
/* Buttons still held on the library pad playing in this port. */
unsigned port_windows_gamepad_held(int port);
/* Hand the report pad's port to its copy. With -1, keep the copy in
   place. Return the copy's actual port or -1 if it left. */
int port_windows_gamepad_moves(int number, int port);

/* a gamepad's state in the game's terms, for the device backends
   (input_read_gamepads, input_gamepads.cpp, reads digital button j from bit
   1 << j of the state's buttons and analog button j from byte j of its
   analog buttons; gamepad_evdev_layout.c maps the kernel's button codes) */
#define PORT_PAD_UP 0x01
#define PORT_PAD_DOWN 0x02
#define PORT_PAD_LEFT 0x04
#define PORT_PAD_RIGHT 0x08
#define PORT_PAD_START 0x10
#define PORT_PAD_BACK 0x20
#define PORT_PAD_LEFT_THUMB 0x40
#define PORT_PAD_RIGHT_THUMB 0x80

enum
{
	PORT_ANALOG_A,
	PORT_ANALOG_B,
	PORT_ANALOG_X,
	PORT_ANALOG_Y,
	PORT_ANALOG_BLACK,
	PORT_ANALOG_WHITE,
	PORT_ANALOG_LEFT_TRIGGER,
	PORT_ANALOG_RIGHT_TRIGGER,
	PORT_ANALOG_COUNT
};
/* 1 when the game is told of the 50 Hz standard, and not to show 60 with it
   (console.c) */
int port_video_fifty(void);
/* Try the scripted gamepad once (gamepad_script.c). Return 1 for a
   nonempty HALO2_PORT_GAMEPAD_SCRIPT even if the script fails, so
   XInitDevices skips the host backend. Return 0 otherwise. */
int port_gamepad_script_start(void);
/* Returns the ports the script owns, a bit for each (port 0 is bit 0), or 0
   with no script. They are the first port and each pad that the script's
   lines name (pad N). Before the start each call reads the file for them,
   quietly, and returns 0 when it cannot be read. After the start the answer
   is what the start found, with the pads of the lines that a followed file
   has added. port_gamepad_claim leaves them all free. The window asks for the
   first port alone, with port_gamepad_script_port (host_input.h) */
unsigned port_gamepad_script_ports(void);
/* 1 while a film is shown (port_gamepad_film). The script waits
   until the film ends to check which game screen is showing. */
int port_gamepad_film_shown(void);
/* 1 while the port's main gamepad is connected. A keyboard connected
   through port_gamepad_beside alone does not count. */
int port_gamepad_connected(int port);
/* port_gamepad_claim (host_input.h) for one port alone: that port, or -1
   when it is taken and not lent, or the script's */
int port_gamepad_claim_port(int port);
/* port_gamepad_set_state (host_input.h) with the moment the gamepad changed,
   on the steady clock in nanoseconds (0: now), for a backend that learns of
   a change later than it was */
void port_gamepad_set_state_at(int port, uint64_t when, WORD buttons, const BYTE analog[8], short left_x, short left_y,
	short right_x, short right_y);
/* whether the game has read a port's newest state is a host call too,
   port_gamepad_state_read (host_input.h) */

/* ---- time (times.c) ---- */

/* the host's time now, as a console file time (100 ns since 1601) */
uint64_t port_file_time_now(void);
/* a host time (seconds and nanoseconds since 1970) as a file time */
uint64_t port_file_time_from_unix(int64_t seconds, long nanoseconds);
void port_file_time_store(FILETIME *time, uint64_t value);

#endif
