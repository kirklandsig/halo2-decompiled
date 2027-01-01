/* port/runtime/host_faults.h

   Host calls for handling faults, for reporting crashes, stack overflows
   and a game that shows no new picture, and for ending a run.
   On x86 the runtime also handles SSE instructions that fault
   because their memory operands are unaligned.

   On x86 Linux and Windows, sse_fixup.c installs the fix-up at startup.
   If host code installs its own fault handler later, call
   port_sse_fixup_install afterwards. The fix-up gets the first chance
   to handle a fault and passes the rest on.

   On Linux, call port_host_fault_stack first in each thread that host
   code starts with pthread_create. The runtime does this for the main
   thread and most of the threads it starts.

   C calling convention on both sides and no platform type, so host code
   and a game object can include it alike. */
#ifndef PORT_HOST_FAULTS_H
#define PORT_HOST_FAULTS_H

#include "host_paths.h" /* PORT_HOST_CALL */

#ifdef __cplusplus
extern "C" {
#endif

/* Install the x86 fix-up ahead of other fault handlers. On x86 each call checks
   HALO2_PORT_SSE_FIXUP. A value of "0" removes the fix-up.

   On x86 Linux the same handler writes the runtime's crash report. This
   call installs or removes it for SIGSEGV, SIGBUS, SIGILL, SIGFPE and SIGABRT.
   Save the previous signal actions for faults the fix-up leaves
   unhandled. Repeated calls preserve those actions. On Windows, install
   the fix-up as the first vectored exception handler.

   Return 1 if installed (on Linux, for SIGSEGV), 0 if disabled or refused.
   ARM Linux returns 0. Call from one thread at a time, between faults. */
int PORT_HOST_CALL port_sse_fixup_install(void);

/* Return the total number of SSE instructions the fix-up has completed,
   including packed arithmetic. If places is non-null, store the number
   of distinct instruction addresses in *places, up to 64. Repeated
   executions count toward the total. Thread-safe. Both counts are
   zero on ARM Linux. */
unsigned long PORT_HOST_CALL port_sse_fixup_count(unsigned long *places);

/* On Linux, give the calling thread an alternate signal stack so the
   fault handler can run even when the thread exhausts its own stack.
   Keep an existing alternate stack. A new one has at least 64 KB and
   the runtime frees it when the thread ends.

   Return 1 on success. Return 0 on failure or when HALO2_PORT_FAULT_STACK
   is "0". Each call checks the setting. Repeated calls are safe.

   On x86 Linux, fault_stack_linux.h also protects a page below each new
   alternate stack and tries to record the normal stack bounds to identify overflows.
   On ARM Linux, arm_faults.c supplies the alternate stack.

   On Windows, the startup code in windows/start_crash.h requests room
   for crash reports on the main thread and each thread that pthread_create
   starts if the stack is large enough. The request can fail.
   port_host_fault_stack in host_windows_threads.c returns 1 if the
   program has that startup code and 0 otherwise. It does not check
   whether the request succeeded.

   Do not call from a signal handler.

   port/online/build_test.py links sse_fixup.c by name for this call.
   Update that build if the x86 Linux definition moves. */
int PORT_HOST_CALL port_host_fault_stack(void);

/* Request shutdown when the player closes the game window.
   On Linux and Windows the runtime writes a line to standard error
   and starts the same shutdown as Ctrl+C.

   On the Mac, wait for pending saves, flush the output and end the
   process with status 0 without running exit handlers.

   On Linux, send SIGINT to this process. Restore the default action
   first if SIGINT is ignored. With the default action, port_files_finish
   waits up to three seconds for writes before the signal ends the process
   without running exit handlers. With a SIGINT handler, the call can
   return, and port_host_end_limit bounds that shutdown.

   On Windows, windows/start_exit.h starts a thread that calls exit with
   status 0xc000013a. The caller continues while exit handlers run.
   If the thread cannot start, the caller runs exit itself. Further
   calls do nothing once a console event or interrupt has started shutdown.
   Another Ctrl+C ends the process immediately.

   Any thread may call this. Do not call from a signal or exit handler. */
void PORT_HOST_CALL port_host_interrupt(void);

/* On Linux, call this before exit to limit shutdown to 15 seconds.
   A stalled exit handler would otherwise keep the game's folders locked.
   Only the first call tries to start the timer and sets the status.

   On timeout, write a line to standard error and end the process with
   the supplied status. A status of -1 requests termination by SIGINT.
   Do not call from a signal handler.

   program_end_linux.h supplies this call and the one above. On Windows,
   exit enforces the same limit itself (windows/start_exit.h). */
#ifdef __ELF__ /* Linux: a test for the game's msvc-elf target has no __linux__ */
void PORT_HOST_CALL port_host_end_limit(int status);

/* On x86 Linux, write one closing line after the report of a crash. It tells
   the reader which line further up describes the crash in words. If
   player.c finds a readable make-report.sh beside the program at startup,
   it also names the file to send for help. A signal handler that reports a fault in many lines of its own calls
   this after them, since a player in a terminal and a reader of the log see
   the end first. Nothing is written if the runtime has reported no crash.

   fault_report_linux.h supplies this call. port/linker/missing_code.s makes it. */
void PORT_HOST_CALL port_fault_last_words(void);

/* On x86 Linux, write the calling thread's place and its callers for a
   game that shows no new picture (port/link/standstill.c). Call it from a
   signal handler with the interrupted context, the handler's third
   argument. fault_report_linux.h supplies it. */
void PORT_HOST_CALL port_fault_thread_place(const void *context);
#else
/* On Windows, write where other threads are and their callers, for a game that
   shows no new picture (port/link/standstill.c). A thread with no caller
   found gets no line, unless it is the main thread. Each
   thread is held still while its registers and stack are read, and then goes
   on. windows/start_watch.h supplies this call. */
void PORT_HOST_CALL port_windows_threads_places(void);
#endif

#ifdef __cplusplus
}
#endif

#endif
