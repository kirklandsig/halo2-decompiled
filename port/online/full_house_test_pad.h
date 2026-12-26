/* port: the gamepad's buttons as the full house's players press them: their
   places in s_pad_state's analog, which port_gamepad_set_state takes. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_PAD_H
#define PORT_ONLINE_FULL_HOUSE_TEST_PAD_H

enum
{
	PAD_JUMP = 0,			/* A; in a vehicle the brake */
	PAD_BLOW = 1,			/* B */
	PAD_USE = 2,			/* X */
	PAD_SWITCH_WEAPON = 3,		/* Y */
	PAD_SWITCH_GRENADE = 4,		/* black */
	PAD_RADIO = 5,			/* white */
	PAD_GRENADE = 6,		/* the left trigger: a grenade, or the weapon in the second hand */
	PAD_FIRE = 7			/* the right one */
};

#endif
