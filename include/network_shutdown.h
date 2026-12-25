/* Network shutdown cancels online work and closes sessions before releasing their channels. */

#ifndef NETWORK_SHUTDOWN_H
#define NETWORK_SHUTDOWN_H

class c_network_message_type_table;
class c_session_message_dispatcher;

/* The running flag guards the whole shutdown, including calls from an incomplete startup. */
void network_shut_down_subsystems(void);

extern c_network_message_type_table *g_network_message_registry;
extern c_session_message_dispatcher *g_session_message_dispatcher;

#endif
