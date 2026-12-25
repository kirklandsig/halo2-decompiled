/* Each asynchronous save keeps a copy of the variant in the request until the write finishes. */

#ifndef SAVED_GAME_VARIANT_WRITER_H
#define SAVED_GAME_VARIANT_WRITER_H

/* If allocation fails, the game saves synchronously. */
void __stdcall saved_game_store_variant(long controller, long file_index, void *variant, long slots);

#endif
