/* The network observer asks each session which channels it trusts and which connections it may retry.
   It also tells the session when a connection changes or a channel closes. */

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

	/* The observer sets force when reconnecting a previously connected channel. This lets the host
	   retry a machine with no players. A peer that has begun leaving still refuses the retry. */
	virtual bool channel_may_retry_connection(long channel_index, bool force) { return false; }

	/* A peer announces itself when its connection to the host opens. On disconnect the host forgets
	   the versions sent to that peer so it can send full updates when the peer returns. */
	virtual void channel_connection_changed(long channel_index, long local_sequence, bool connected) {}
	virtual void channel_closed(long channel_index) {}

	/* A channel can have a member slot before the roster arrives. Return NONE for no slot. */
	virtual long find_member_by_channel(long channel_index) { return NONE; }
};

#endif
