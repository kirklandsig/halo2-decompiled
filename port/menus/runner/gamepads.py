"""The gamepads as the game has read them: how many of its reads each button has been down, and what that moves."""
from runner.memory import read_block

# Each of four gamepads has a byte per button counting consecutive reads down, up to 255.
# input_read_gamepads clears the count on release. Analog counts use the previous read's pressure.
# tests/readings.py checks the offsets against include/players/input_gamepads.h.
INPUT = "g_input_globals"
INPUT_STATES, INPUT_STATE_SIZE, INPUT_PADS = 0x24, 0x48, 4
# in a state: the counts of the analog and of the digital buttons
ANALOG_FRAMES, BUTTON_FRAMES = 0x10, 0x18
PADS = 4                                                # the gamepads a script can name
# Keep each group in the order of its counts in the gamepad state.
ANALOG_BUTTONS = ("a-button", "b-button", "x-button", "y-button", "black-button", "white-button",
                  "left-trigger", "right-trigger")
DPAD = ("dpad-up", "dpad-down", "dpad-left", "dpad-right")
DIGITAL_BUTTONS = DPAD + ("start-button", "back-button", "left-thumb", "right-thumb")
BUTTONS = ANALOG_BUTTONS + DIGITAL_BUTTONS
READ_BUTTONS = {name: offset for offset, name in enumerate(ANALOG_BUTTONS, ANALOG_FRAMES)}
READ_BUTTONS.update({name: offset for offset, name in enumerate(DIGITAL_BUTTONS, BUTTON_FRAMES)})


def read_counts(mem, base):
    """Return the count of reads down for every (gamepad index, button), or None on a failed read.
    Gamepad indices start at 0. BASE is the address of g_input_globals."""
    raw = read_block(mem, base + INPUT_STATES, INPUT_PADS * INPUT_STATE_SIZE)
    if raw is None:
        return None
    counts = {}
    for pad in range(INPUT_PADS):
        for button, off in READ_BUTTONS.items():
            counts[(pad, button)] = raw[pad * INPUT_STATE_SIZE + off]
    return counts


def dpad_moves(most):
    """Estimate focus moves from the highest observed count of reads down.
    For slow frames (250 ms or more), count the first read and every read
    from the third on (controller_button_pressed_or_held, controller_send_direction_event)."""
    if not most:
        return 0
    return 1 if most <= 2 else most - 1
