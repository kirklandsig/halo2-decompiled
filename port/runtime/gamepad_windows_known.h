/* port/runtime/gamepad_windows_known.h: the port's own maps of buttons and
   axes, for gamepad_windows_maps.c, which includes it. They are used for a pad
   that has no line of the player's or a launcher's. port_joy_known gives them
   by model. For an unknown model, port_joy_own_map can also try the two
   PlayStation layouts. Both require 13 or 14 buttons and a direction pad.
   The PlayStation 3 layout requires four centered axes, X, Y, Z and R.
   The PlayStation 4 layout requires six axes. Of the last three in map
   order, two must read near their minimum and one near its center.

   A map is written as the fields of a player's line are: b0 is a button, a0 an
   axis and h0.1 a direction (gamepad_windows_maps.c, "Maps").

   The orders and the models are from SDL's list of game controllers for
   Linux, whose kernel counts the buttons and axes of these pads as Windows's
   joystick calls do. Of a pad with Nintendo's letters the places count: the
   game's A is the lowest of the four buttons. An order that only one model
   has is left to the player's line. */

#ifndef PORT_GAMEPAD_WINDOWS_KNOWN_H
#define PORT_GAMEPAD_WINDOWS_KNOWN_H

/* what all of them share, and where most have back, start and the sticks' presses */
#define PORT_JOY_LEFT_SIDE "leftx:a0,lefty:a1,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
#define PORT_JOY_MIDDLE "back:b8,start:b9,leftstick:b10,rightstick:b11,"
/* the bumpers before the triggers, and the triggers before the bumpers */
#define PORT_JOY_BUMPERS_FIRST "leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,"
#define PORT_JOY_TRIGGERS_FIRST "lefttrigger:b4,righttrigger:b5,leftshoulder:b6,rightshoulder:b7,"

/* The PlayStation pads' order. The triggers of those for the PlayStation 4
   are axes between the right stick's two, on the others they are buttons */
#define PORT_JOY_PLAYSTATION_4 PORT_JOY_LEFT_SIDE PORT_JOY_MIDDLE "x:b0,a:b1,b:b2,y:b3,leftshoulder:b4,rightshoulder:b5," \
	"rightx:a2,lefttrigger:a3,righttrigger:a4,righty:a5"
#define PORT_JOY_PLAYSTATION_3 PORT_JOY_LEFT_SIDE PORT_JOY_MIDDLE PORT_JOY_BUMPERS_FIRST "x:b0,a:b1,b:b2,y:b3,rightx:a2,righty:a3"

static const struct
{
	const char *fields;
	unsigned long models[30]; /* each the maker's number << 16 | the model's; 0 ends them */
} port_joy_known[] = {
	/* pads for the PlayStation 3 and pads with a cable for the Switch, and
	   Logitech's with their switch at D */
	{PORT_JOY_PLAYSTATION_3,
		{0x044fd009, 0x046dc216, 0x046dc218, 0x046dc219, 0x046dcad1, 0x07383250, 0x07383384, 0x07383480, 0x07385266, 0x07388818,
		0x0e6f011e, 0x0e6f0130, 0x0e6f0214, 0x0f0d005f, 0x0f0d006b, 0x0f0d006e, 0x0f0d0085, 0x15320402, 0x1a340836, 0x20d6a711,
		0x20d6a713, 0x25f083c1, 0x2c222302, 0x2c222502, 0x64696469, 0x75451122}},
	/* the same, but the four buttons are counted from the uppermost round to
	   the right */
	{PORT_JOY_LEFT_SIDE PORT_JOY_MIDDLE PORT_JOY_BUMPERS_FIRST "y:b0,b:b1,a:b2,x:b3,rightx:a2,righty:a3",
		{0x0e8f0003, 0x0e8f0008, 0x0f0d00aa, 0x11ff3331, 0x20e85860, 0x25630523, 0x25630575, 0x25f0c121}},
	/* ... or from A to Y */
	{PORT_JOY_LEFT_SIDE PORT_JOY_MIDDLE PORT_JOY_BUMPERS_FIRST "a:b0,b:b1,x:b2,y:b3,rightx:a2,righty:a3",
		{0x0c454320, 0x11c955f0, 0x146b0c01, 0x1a340809, 0x53476d61, 0x694c7250}},
	/* two makers' adapters for the PlayStation 2's pad: the first has the right
	   stick's two axes swapped, the second start before back */
	{PORT_JOY_LEFT_SIDE PORT_JOY_MIDDLE PORT_JOY_TRIGGERS_FIRST "y:b0,b:b1,a:b2,x:b3,rightx:a3,righty:a2", {0x08100001, 0x08100003}},
	{PORT_JOY_LEFT_SIDE "start:b8,back:b9,leftstick:b10,rightstick:b11," PORT_JOY_TRIGGERS_FIRST "y:b0,b:b1,a:b2,x:b3,rightx:a2,righty:a3",
		{0x09250005, 0x09258866}},
	/* 8BitDo's with two sticks, whose numbers have gaps */
	{PORT_JOY_LEFT_SIDE "b:b0,a:b1,y:b3,x:b4,leftshoulder:b6,rightshoulder:b7,lefttrigger:b8,righttrigger:b9,back:b10,start:b11,"
		"leftstick:b13,rightstick:b14,rightx:a2,righty:a3", {0x20029000, 0x2dc86002, 0x2dc86102, 0x38200009}},
};

#endif
