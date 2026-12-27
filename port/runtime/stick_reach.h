/* port/runtime/stick_reach.h: a real gamepad's sticks given the reach of the
   console's, for input.c on every system.

   The game was made for a stick whose axes come to their ends before the stick
   comes to its edge. Many of today's pads are exactly round: pushed all the way
   but 25 degrees off straight, the longer axis stops at nine tenths. The game
   takes a dead zone off each axis and turns faster only near an axis's end, so
   on such a pad the view would turn at a fraction of its speed in the directions
   between straight and diagonal. A stick at its edge cannot be pushed further,
   so the port adds what is missing there. */
#ifndef PORT_STICK_REACH_H
#define PORT_STICK_REACH_H

/* The part of the travel that stays as the pad gives it, for aiming, and how much
   further than its edge a stick then reaches. The game asks for 1.06 at least:
   with less, a full push of a round stick is no full push in some directions
   (gamepad_range_test.cpp tries each degree). */
#define PORT_STICK_PLAIN 0.8
#define PORT_STICK_REACH 1.1

/* Gives an axis's place, 1 at its end, as the game's number. */
static short port_stick_number(double place)
{
	const double number = place * 32767.0;
	return (short)(number < -32768.0 ? -32768.0 : number > 32767.0 ? 32767.0 : number < 0 ? number - 0.5 : number + 0.5);
}

/* Lengthens a stick's push past PORT_STICK_PLAIN of the travel, the more the
   nearer it is to the edge, and leaves its direction as it is up to an axis's end. */
static void port_stick_reach(short *x, short *y)
{
	const double plain = PORT_STICK_PLAIN * PORT_STICK_PLAIN;
	const double across = *x / 32767.0, up = *y / 32767.0;
	const double push = across * across + up * up; /* (squared, as PLAIN is: it needs no root) */
	double part, longer;
	if (push <= plain)
		return;
	part = push < 1.0 ? (push - plain) / (1.0 - plain) : 1.0;
	longer = 1.0 + part * (PORT_STICK_REACH - 1.0);
	*x = port_stick_number(across * longer);
	*y = port_stick_number(up * longer);
}

#endif
