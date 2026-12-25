"""The gamepads as the game has read them: how many of its reads each button has been down, and what that moves."""

# The input globals (include/input_gamepads.h): a state for each of four gamepads, and in it the reads each button has
# been down, a byte a button. input_read_gamepads adds one a read while the button is down and clears it when it is up;
# the count of an analog button follows its state one read late. (tests/readings.py holds these offsets to the source.)
INPUT = "g_input_globals"
INPUT_STATES, INPUT_STATE_SIZE, INPUT_PADS = 0x24, 0x48, 4
# in a state: the counts of the analog and of the digital buttons
ANALOG_FRAMES, BUTTON_FRAMES = 0x10, 0x18
PADS = 4                                                # the gamepads a script can name
# the buttons in the order of a state's values: eight analog ones, then the digital ones; and where each one's count is
BUTTONS = ("a-button", "b-button", "x-button", "y-button", "black-button", "white-button", "left-trigger",
           "right-trigger", "dpad-up", "dpad-down", "dpad-left", "dpad-right", "start-button", "back-button",
           "left-thumb", "right-thumb")
READ_BUTTONS = dict((name, ANALOG_FRAMES + i if i < 8 else BUTTON_FRAMES + i - 8) for i, name in enumerate(BUTTONS))
DPAD = BUTTONS[8:12]


def read_counts(mem, base):
    """{(gamepad, button): frames down} for the buttons the scripts press, or None when the memory cannot be read."""
    try:
        mem.seek(base + INPUT_STATES)
        raw = mem.read(INPUT_PADS * INPUT_STATE_SIZE)
    except (OSError, ValueError, OverflowError):
        return None
    if len(raw) != INPUT_PADS * INPUT_STATE_SIZE:
        return None
    counts = {}
    for pad in range(INPUT_PADS):
        for button, off in READ_BUTTONS.items():
            counts[(pad, button)] = raw[pad * INPUT_STATE_SIZE + off]
    return counts


def dpad_moves(most):
    """The focus moves a d-pad press made, from the most frames the game
    counted it down: one on the first read, none on the second, one on
    each read from the third (controller_button_is_repeating, controller_send_direction_event at a frame
    of 250 ms or more)."""
    if not most:
        return 0
    return 1 if most <= 2 else most - 1
