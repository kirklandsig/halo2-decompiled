/* The physics type registry copies joint and sleep settings between live objects and their saved descriptions.
   Joint exports include both bodies. Imports restore the priority and settings but keep the current bodies. */

#ifndef HAVOK_JOINT_AND_DEACTIVATOR_SETTINGS_H
#define HAVOK_JOINT_AND_DEACTIVATOR_SETTINGS_H

class c_havok_ball_socket;
struct s_havok_ball_socket_description;
class c_havok_motion_deactivator;
struct s_havok_deactivation_settings;
class c_havok_spring;
struct s_havok_spring_description;
class c_havok_prismatic;
struct s_havok_prismatic_description;

void __cdecl havok_ball_socket_export(c_havok_ball_socket *object, s_havok_ball_socket_description *description);
void __cdecl havok_ball_socket_import(
	c_havok_ball_socket *object, s_havok_ball_socket_description const *description);

/* Copy the strict and relaxed sleep limits and the squared shape radius between a deactivator and its settings.
   Import leaves the strict and relaxed reference poses alone. */
void __cdecl havok_deactivator_export_settings(
	c_havok_motion_deactivator *object, s_havok_deactivation_settings *description);
void __cdecl havok_deactivator_import_settings(
	c_havok_motion_deactivator *object, s_havok_deactivation_settings const *description);

void __cdecl havok_spring_export_description(c_havok_spring *object, s_havok_spring_description *description);
void __cdecl havok_spring_import_description(
	c_havok_spring *object, s_havok_spring_description const *description);

void __cdecl havok_prismatic_export_description(
	c_havok_prismatic *object, s_havok_prismatic_description *description);

/* Restores priority and slider settings from description, keeping the current bodies.
   Keeps the slider settings even when the axes or travel limits fail validation. */
void __cdecl havok_prismatic_import_description(
	c_havok_prismatic *object, s_havok_prismatic_description const *description);

#endif
