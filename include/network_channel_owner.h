/* The network observer asks each session which channels it trusts and when they may send.
   It also tells the session when a channel connects or closes. */

#ifndef NETWORK_CHANNEL_OWNER_H
#define NETWORK_CHANNEL_OWNER_H

#include "base_definitions.h"

/* A session owns the observer channels for its members. It leaves channel_closed empty. */
class c_network_channel_owner
{
public:
	/* In a live session peers trust the host and the host trusts its members. */
	virtual bool channel_is_host_or_local(long channel_index) { return false; }
	virtual bool channel_is_trusted(long channel_index) { return false; }

	/* Force lets the host send to an empty machine. A peer that has begun leaving still cannot send. */
	virtual bool channel_may_send(long channel_index, bool force) { return false; }

	/* Reconnect to the host or reset the saved versions after a lost connection. */
	virtual void channel_connection_changed(long channel_index, long remote_index, bool connected) {}
	virtual void channel_closed(long channel_index) {}

	/* A channel can have a member slot before the roster arrives. Return NONE for no slot. */
	virtual long find_member_by_channel(long channel_index) { return NONE; }
};

#endif
