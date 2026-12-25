/* The registry of the session keys, eight at most. */

#ifndef XNET_KEY_REGISTRY_H
#define XNET_KEY_REGISTRY_H

/* Creates a host key and marks its identifier for online play or system link. Local sessions use zeros.
   Even if key creation fails, the function tries to register the key and returns the registration
   result. */
bool __fastcall transport_security_create_key(long local, long index, bool online);

#endif
