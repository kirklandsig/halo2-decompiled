/* The renderer advances the texture cache once per frame. Retrying a memory request can advance it again. */

#ifndef XBOX_TEXTURE_CACHE_UPDATE_H
#define XBOX_TEXTURE_CACHE_UPDATE_H

/* Calls the update callbacks of borrowed blocks. Handles up to five predicted bitmap requests
   unless the read queue is busy. Every call advances the frame counter and clears the load count.
   The first call past the deadline updates the mipmap bias and sets the next deadline 200 milliseconds
   ahead. A higher bias favors smaller versions of textures when dynamic scaling is enabled. */
void __fastcall texture_cache_update_frame(void);

#endif
