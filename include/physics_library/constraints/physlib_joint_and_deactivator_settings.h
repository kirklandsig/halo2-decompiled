/* The physics type registry copies joint and sleep settings between live objects and their saved descriptions.
   Joint exports include both bodies. Imports restore the priority and settings but keep the current bodies. */

#ifndef PHYSLIB_JOINT_AND_DEACTIVATOR_SETTINGS_H
#define PHYSLIB_JOINT_AND_DEACTIVATOR_SETTINGS_H

class c_physlib_ball_socket;
struct s_physlib_ball_socket_description;
class c_physlib_motion_deactivator;
struct s_physlib_deactivation_settings;
class c_physlib_spring;
struct s_physlib_spring_description;
class c_physlib_prismatic;
struct s_physlib_prismatic_description;

void __cdecl physlib_ball_socket_export(c_physlib_ball_socket *object, s_physlib_ball_socket_description *description);
void __cdecl physlib_ball_socket_import(
	c_physlib_ball_socket *object, s_physlib_ball_socket_description const *description);

/* Copy the strict and relaxed sleep limits and the squared shape radius between a deactivator and its settings.
   Import leaves the strict and relaxed reference poses alone. */
void __cdecl physlib_deactivator_export_settings(
	c_physlib_motion_deactivator *object, s_physlib_deactivation_settings *description);
void __cdecl physlib_deactivator_import_settings(
	c_physlib_motion_deactivator *object, s_physlib_deactivation_settings const *description);

void __cdecl physlib_spring_export_description(c_physlib_spring *object, s_physlib_spring_description *description);
void __cdecl physlib_spring_import_description(
	c_physlib_spring *object, s_physlib_spring_description const *description);

void __cdecl physlib_prismatic_export_description(
	c_physlib_prismatic *object, s_physlib_prismatic_description *description);

/* Restores priority and slider settings from description, keeping the current bodies.
   Keeps the slider settings even when the axes or travel limits fail validation. */
void __cdecl physlib_prismatic_import_description(
	c_physlib_prismatic *object, s_physlib_prismatic_description const *description);

#endif
