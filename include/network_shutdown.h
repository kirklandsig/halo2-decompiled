/* Network shutdown cancels online work and closes sessions before releasing their channels. */

#ifndef NETWORK_SHUTDOWN_H
#define NETWORK_SHUTDOWN_H

class c_network_message_type_table;
class c_session_message_dispatcher;

/* The table of message types, shared by the gateway, the dispatcher and the channel observer, and the dispatcher
   that routes incoming messages. Network startup sets both pointers and shutdown clears them. */
extern c_network_message_type_table *g_network_message_registry;
extern c_session_message_dispatcher *g_session_message_dispatcher;

/* Stop the network subsystems. Disconnect the dispatcher and gateway before closing the link.
   Do nothing unless the network is running. */
void network_shut_down_subsystems(void);

#endif
