# Results servers

`g_online_result_cache` holds the list of servers that take [multiplayer
results](multiplayer_results.md) and the results of finished campaign levels.
`online_result_cache_start` asks for up to eight servers, drops the old registration
and marks the list invalid.
`online_result_query_finish` closes the task and makes the list valid only for a successful,
nonempty result. It reads the reply only if the user is still signed in and the
[optional service](sign_in.md) `0x4d530064` is available. It then shuffles a valid
list by swapping whole records. The shuffle's
unsigned loop bound subtracts one from the count, so the nonempty check matters.

`s_online_upload_server` uses two-byte packing. The entity begins at zero, the address at `0xa`,
the key identifier at `0x30` and the key at `0x3a`. Each record occupies `0x4a` bytes. The list
with its count and registration fields takes `0x260` bytes. The cache with its validity flag and
task takes `0x268`.

`online_result_get_address` expects an index into a valid list. On success it writes the
address through its second argument and returns true. It reuses the cached address for the
registered index. For a different index it clears the old registration before trying the
new one. If the old address is nonzero, cleanup closes the connection behind it and clears it
before unregistering the key.

If key registration or address conversion fails, the function returns false and leaves
the caller's address untouched. A conversion failure also undoes the new registration.

[online_result_cache.cpp](../../src/network/online/online_result_cache.cpp) · [online_result_cache.h](../../include/network/online/online_result_cache.h)
