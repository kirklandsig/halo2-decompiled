/* The texture cache's update for each frame. */

#ifndef XBOX_TEXTURE_CACHE_UPDATE_H
#define XBOX_TEXTURE_CACHE_UPDATE_H

/* Updates the locks, loads the predicted bitmaps and counts the frame. It updates the scale when the clock
   passes the deadline set 200 milliseconds after the previous update. It then clears the frame load
   count. */
void __fastcall texture_cache_update_frame(void);

#endif
