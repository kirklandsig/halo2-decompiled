/* port/runtime/log_limit.h: declares the lock shared by two log operations.
   log_limit.c trims the log. When the game starts without a terminal,
   player.c can move the log from memory to a file. */
#ifndef PORT_LOG_LIMIT_H
#define PORT_LOG_LIMIT_H

/* waits for the turn, so long at most: 1 when the caller has it, and gives it
   back with port_log_give; 0 when another still has it */
int port_log_take(int milliseconds);
void port_log_give(void);
#ifndef _WIN32
/* whether the lines go to a log, or a memory, of the program's own (player.c) */
int port_log_own(void);
#endif

#endif
