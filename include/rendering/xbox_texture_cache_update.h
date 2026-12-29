/* The update of the texture cache, which the renderer runs once per frame. Other code can borrow memory from the cache,
   and the first retries of such a request run the update again. */

#ifndef XBOX_TEXTURE_CACHE_UPDATE_H
#define XBOX_TEXTURE_CACHE_UPDATE_H

/* Runs the update. It calls back those who borrowed blocks of the cache and asked for it, starts loading bitmaps that
   will be needed later, and advances the cache's frame counter.
   Each call handles up to five requests for later bitmaps. It skips them if async_globals.tasks_added exceeds 25
   (k_texture_cache_tasks_added_limit) when the check runs before the loop. That count covers asynchronous tasks
   of every kind, even some finished ones.
   Each call also sets back to zero the count of reads queued since the last update. A read fetches a bitmap in one
   size: full, half or quarter.
   The first call past the deadline updates the mipmap bias and sets the next deadline 200 milliseconds
   ahead. A higher bias favors smaller versions of textures when dynamic scaling is enabled. */
void __fastcall texture_cache_update_frame(void);

#endif
