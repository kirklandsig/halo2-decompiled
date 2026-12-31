/* port: the network and online service stand-ins clear some output
   records even on failure. Skip a record if the caller passed NULL. */
#ifndef PORT_ONLINE_OFFLINE_H
#define PORT_ONLINE_OFFLINE_H

#include "system_types.h"

static inline void port_clear(void *data, DWORD size)
{
	BYTE *bytes = (BYTE *)data;
	if (!bytes)
		return;
	for (DWORD i = 0; i < size; i++)
		bytes[i] = 0;
}

#endif
