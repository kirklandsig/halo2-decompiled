/* The removal of all projectiles, which the start of a cutscene uses to clear the scene. */

#ifndef PROJECTILE_CLEANUP_H
#define PROJECTILE_CLEANUP_H

/* Asks for the deletion of every projectile (object type 5, mask 0x20). A network client (mode 4) leaves
   them to the host. */
void __fastcall projectile_delete_all(void);

#endif
