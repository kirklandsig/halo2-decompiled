/* Each asynchronous save keeps a copy of the variant in the request until the write finishes. */

#ifndef SAVED_GAME_VARIANT_WRITER_H
#define SAVED_GAME_VARIANT_WRITER_H

/* Copies one s_game_variant. batch is the address of a c_saved_game_request_group, or zero for a single
   save. A single save shows progress when the asynchronous call succeeds and retries synchronously if it
   fails. A batch keeps its requests even on failure. Allocation failure always uses a synchronous save. */
void __stdcall saved_game_store_variant(long controller, long file_index, void *variant, long batch);

#endif
