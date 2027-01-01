/* port/runtime/windows/new_process.h: what the system is given and gives back
   when one of the port's Windows programs starts a program: the game when it
   starts itself again (places_windows.c) or for a player (launch_windows.c),
   the PC check when it starts its parts (pc_check.c) or the game
   (pc_check_game.c), and the settings window (settings_cards.c and
   settings_folder.c). These are 32-bit STARTUPINFOW and PROCESS_INFORMATION. */
#ifndef PORT_NEW_PROCESS_H
#define PORT_NEW_PROCESS_H

struct port_start_up
{
	unsigned long size;
	unsigned short *reserved, *desktop, *title;
	unsigned long x, y, width, height, columns, rows, colors, flags;
	unsigned short show, more_size;
	void *more, *input, *output, *errors;
};
#define START_USES_HANDLES 0x100 /* STARTF_USESTDHANDLES */

struct port_process
{
	void *process, *thread;
	unsigned long process_id, thread_id;
};

/* Starts a process and returns a nonzero value on success. PROCESS then holds
   the handles and IDs of the new process and its first thread. PROGRAM names
   the file. If supplied, LINE holds the command line and must be writable.
   If INHERIT is nonzero, the new process gets every inheritable handle. */
__declspec(dllimport) int __stdcall CreateProcessW(const unsigned short *program, unsigned short *line, void *process_rules,
	void *thread_rules, int inherit, unsigned long flags, void *environment, const unsigned short *folder,
	struct port_start_up *start, struct port_process *process);
__declspec(dllimport) int __stdcall GetExitCodeProcess(void *process, unsigned long *status);

/* lets a handle be handed on: MASK and FLAGS are both HANDLE_INHERITABLE */
__declspec(dllimport) int __stdcall SetHandleInformation(void *handle, unsigned long mask, unsigned long flags);
#define HANDLE_INHERITABLE 1

#endif
