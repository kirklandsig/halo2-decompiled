/* port/runtime/log_limit.h: whose turn it is at the log's file. Two take turns:
   the cut that keeps it short (log_limit.c), and the lines' way from the memory
   to the file at a start that nobody watches (player.c). */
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
