/* Each asynchronous save keeps a copy of the variant in the request until the write finishes. */

#ifndef SAVED_GAME_VARIANT_WRITER_H
#define SAVED_GAME_VARIANT_WRITER_H

/* Saves a copy in the background. With no batch (slots zero), shows progress on success and retries synchronously
   if queuing fails. A batch owns its requests even on failure. Allocation failure always uses a synchronous
   save. */
void __stdcall saved_game_store_variant(long controller, long file_index, void *variant, long slots);

#endif
