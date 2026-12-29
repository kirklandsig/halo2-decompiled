/* port/runtime/input_presses.h: a gamepad's buttons between two of the game's
   reads, for input.c alone. The console's game reads its gamepads once a
   picture and sees what is down at that moment. Here a picture may take longer,
   and a script or a key may change a button twice between two reads. So each
   button counts the presses that the game has still to be given. Every function
   here is called with the input lock held. */
#ifndef PORT_INPUT_PRESSES_H
#define PORT_INPUT_PRESSES_H

/* A button's presses, as the game is to see them (port_input_look,
   port_input_taken). The eight analog buttons come first, then the sixteen
   bits of the others */
#define PORT_INPUT_BUTTONS (PORT_ANALOG_COUNT + 16)
struct port_input_button
{
	BYTE down; /* as the last look had it */
	BYTE given; /* as the game's last read had it */
	BYTE waiting; /* presses the game has not had yet, two at most */
	BYTE highest; /* highest down pressure since port_input_taken last left no presses waiting, including that sample */
	BYTE threshold; /* an analog button is down above this */
	BYTE held_over; /* down since the player was away: up for the game until it is let go */
};

struct port_input_presses
{
	struct port_input_button button[PORT_INPUT_BUTTONS];
	uint64_t last_look_ns; /* the console's last look (port_input_console_looks) */
	uint64_t last_read_ns; /* the game's last read; both in nanoseconds, 0: none yet */
};

/* the console's game reads its gamepads once a picture, and a picture lasts
   two of the television's fields: nanoseconds at 59.94 fields a second, and
   at the 50 of the 50 Hz standard (port_video_fifty) */
#define PORT_INPUT_PICTURE_60 33366667ull
#define PORT_INPUT_PICTURE_50 40000000ull
static uint64_t port_input_picture_ns = PORT_INPUT_PICTURE_60;
/* The longest gap between two reads that still counts as a long frame, in
   nanoseconds. After a longer one the game itself was away (a level's
   loading), as the console's game is then. This is not the player being away
   from the gamepad (held_over, port_input_leave_out). */
#define PORT_INPUT_LONG_GAP_NS 1000000000ull

/* Some PC triggers rest a little above zero. At each map's start the game
   resets its thresholds to zero, so even a resting trigger can count as a
   pull and skip a film. input_read_gamepads raises the threshold only after
   a pull exceeds 32. The port sets its own cutoff at about an eighth of
   the full range and treats readings up to this value out of 255 as zero. */
#define PORT_INPUT_TRIGGER_REST 30

#define PORT_INPUT_RELEASE_MARGIN 0x20
#define PORT_INPUT_PRESS_MARGIN 0x40

/* Returns 1 if an analog button is down at its new pressure, otherwise 0, and
   moves its threshold. While the button is down, the threshold can rise to
   PORT_INPUT_RELEASE_MARGIN below the pressure. While it is up, the threshold
   can fall to PORT_INPUT_PRESS_MARGIN above the pressure. So a player can
   release a trigger partway and pull it again. The margins are the game's
   own (input_read_gamepads). */
static int port_input_analog_down(struct port_input_button *button, BYTE value)
{
	const int down = value > button->threshold;
	if (down)
	{
		if (value - PORT_INPUT_RELEASE_MARGIN > button->threshold)
			button->threshold = (BYTE)(value - PORT_INPUT_RELEASE_MARGIN);
	}
	else if (value + PORT_INPUT_PRESS_MARGIN < button->threshold)
		button->threshold = (BYTE)(value + PORT_INPUT_PRESS_MARGIN);
	return down;
}

/* Samples one source and queues a press when a button goes from up to down.
   Keeps at most two presses per button, counting a press still down at the
   game's last read. */
static void port_input_look(struct port_input_presses *presses, const struct port_input_gamepad *pad)
{
	int i;
	for (i = 0; i < PORT_INPUT_BUTTONS; i++)
	{
		struct port_input_button *button = &presses->button[i];
		const int down = i < PORT_ANALOG_COUNT ? port_input_analog_down(button, pad->bAnalogButtons[i]) :
			pad->wButtons >> (i - PORT_ANALOG_COUNT) & 1;
		if (down && !button->down && button->waiting < (button->given ? 1 : 2))
			button->waiting++;
		if (!down)
			button->held_over = 0;
		button->down = (BYTE)down;
		if (i < PORT_ANALOG_COUNT && down && pad->bAnalogButtons[i] > button->highest)
			button->highest = pad->bAnalogButtons[i];
	}
}

/* Samples a real gamepad's unchanged state at the console's frame intervals
   up to now. A tap between samples is lost, but presses the console would
   have seen during a long frame wait for the game's next reads. */
static void port_input_console_looks(struct port_input_presses *presses,
	const struct port_input_gamepad *pad, uint64_t now)
{
	if (!presses->last_read_ns || now < presses->last_look_ns + port_input_picture_ns)
		return;
	presses->last_look_ns += (now - presses->last_look_ns) / port_input_picture_ns * port_input_picture_ns;
	port_input_look(presses, pad); /* (nothing changed: one look is as good as several) */
}

/* Replaces the source's state. For a real gamepad it samples the old state
   up to the time of the change (when, in monotonic nanoseconds).
   For keys, scripts and other sources it samples every new state. */
static void port_input_change(struct port_input_presses *presses, int is_real_gamepad, uint64_t when,
	struct port_input_gamepad *pad,
	WORD buttons, const BYTE analog[PORT_ANALOG_COUNT], short left_x, short left_y, short right_x, short right_y)
{
	int i;
	if (is_real_gamepad)
		port_input_console_looks(presses, pad, when);
	pad->wButtons = buttons;
	memcpy(pad->bAnalogButtons, analog, sizeof(pad->bAnalogButtons));
	for (i = PORT_ANALOG_LEFT_TRIGGER; i <= PORT_ANALOG_RIGHT_TRIGGER; i++)
		if (analog[i] <= PORT_INPUT_TRIGGER_REST)
			pad->bAnalogButtons[i] = 0;
	pad->sThumbLX = left_x;
	pad->sThumbLY = left_y;
	pad->sThumbRX = right_x;
	pad->sThumbRY = right_y;
	if (!is_real_gamepad)
		port_input_look(presses, pad);
}

/* Report one button as released, counting the eight analog buttons first. */
static void port_input_release_button(struct port_input_gamepad *pad, int index)
{
	if (index < PORT_ANALOG_COUNT)
		pad->bAnalogButtons[index] = 0;
	else
		pad->wButtons &= (WORD)~(1u << (index - PORT_ANALOG_COUNT));
}

/* Returns the source's state for this read, including queued presses.
   Each queued press gives this source one read with the button down. If its last read was down,
   this source reports up first so the game can tell the presses apart. A queued press of a released
   analog button uses the highest pressure recorded for that button.

   After more than a second without a read, the function drops queued presses from real gamepads.
   It keeps up to one per button from other sources because scripted frames can take seconds. */
static struct port_input_gamepad port_input_taken(struct port_input_presses *presses,
	int is_real_gamepad, const struct port_input_gamepad *pad)
{
	struct port_input_gamepad taken = *pad;
	const uint64_t now = port_monotonic_ns();
	const int long_gap = presses->last_read_ns && now - presses->last_read_ns > PORT_INPUT_LONG_GAP_NS;
	int i;
	if (is_real_gamepad && !long_gap)
		port_input_console_looks(presses, pad, now);
	if (long_gap)
	{
		const BYTE keep = is_real_gamepad ? 0 : 1;
		for (i = 0; i < PORT_INPUT_BUTTONS; i++)
			if (presses->button[i].waiting > keep)
				presses->button[i].waiting = keep;
	}
	port_input_look(presses, pad); /* this read's own */
	for (i = 0; i < PORT_INPUT_BUTTONS; i++)
	{
		struct port_input_button *button = &presses->button[i];
		if (!button->waiting)
			button->given = button->down;
		else if (button->given)
		{
			button->given = 0;
			port_input_release_button(&taken, i);
		}
		else
		{
			button->given = 1;
			button->waiting--;
			if (i >= PORT_ANALOG_COUNT)
				taken.wButtons |= (WORD)(1u << (i - PORT_ANALOG_COUNT));
			else if (!button->down)
				taken.bAnalogButtons[i] = button->highest;
		}
		if (i < PORT_ANALOG_COUNT && !button->waiting)
			button->highest = button->down ? pad->bAnalogButtons[i] : 0;
	}
	presses->last_read_ns = now;
	presses->last_look_ns = now;
	return taken;
}

/* Takes out of a gamepad's state what the game is not to have. While the
   player is away from the gamepad, that is every button and stick. After that
   it is each button still held from then, until it is let go. Such a button
   was given as up, so its next press comes at once. */
static void port_input_leave_out(struct port_input_presses *presses, struct port_input_gamepad *taken, int away)
{
	int i;
	if (away)
		memset(taken, 0, sizeof(*taken));
	for (i = 0; i < PORT_INPUT_BUTTONS; i++)
		if (away || presses->button[i].held_over)
		{
			presses->button[i].given = 0;
			port_input_release_button(taken, i);
		}
}

/* whether a press waits for the game's next reads */
static int port_input_waiting(const struct port_input_presses *presses)
{
	int i;
	for (i = 0; i < PORT_INPUT_BUTTONS; i++)
		if (presses->button[i].waiting)
			return 1;
	return 0;
}

#endif
