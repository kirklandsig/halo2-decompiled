/* Clearing shots and grenades from the scene when a cutscene starts. */

#ifndef PROJECTILE_CLEANUP_H
#define PROJECTILE_CLEANUP_H

/* Requests deletion of every projectile. A distributed client leaves deletion to the host. */
void __fastcall projectile_delete_all(void);

#endif
