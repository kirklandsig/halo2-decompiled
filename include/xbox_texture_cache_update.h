/* The renderer advances the texture cache once per frame. Retrying a memory request can advance it again. */

#ifndef XBOX_TEXTURE_CACHE_UPDATE_H
#define XBOX_TEXTURE_CACHE_UPDATE_H

/* Updates borrowed blocks, loads predicted bitmaps and advances the frame counter. The first call past
   the deadline adjusts the mipmap bias and sets the next deadline 200 milliseconds ahead. Every call
   clears the frame load count. */
void __fastcall texture_cache_update_frame(void);

#endif
