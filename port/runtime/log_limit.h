/* port/runtime/log_limit.h: declares the lock shared by log operations.
   log_limit.c trims the log. When the game starts without a terminal,
   player.c can move the log from memory to a file. It tries to take the
   lock for the move and when replacing the log's descriptor after a disk
   returns. Both operations proceed if the wait times out.
   The x86 crash handlers use the lock to wait for these operations. */
#ifndef PORT_LOG_LIMIT_H
#define PORT_LOG_LIMIT_H

/* Tries to take the lock. Returns 1 with the lock held, and the caller
   gives it back with port_log_give. Returns 0 if the lock is still busy
   when the timeout in milliseconds is checked. */
int port_log_take(int milliseconds);
void port_log_give(void);
#ifndef _WIN32
/* whether the lines go to a log, or a memory, of the program's own (player.c) */
int port_log_own(void);
#endif

#endif
