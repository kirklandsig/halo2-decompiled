/* Moving the initial log from memory to disk excludes a cut by the watcher. */
#ifndef PORT_LOG_LIMIT_H
#define PORT_LOG_LIMIT_H

int port_log_take(int milliseconds);
void port_log_give(void);
#ifndef _WIN32
int port_log_own(void);
#endif

#endif
