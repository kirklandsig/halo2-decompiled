/* port/window/window_system_keys.h: the keys of Windows's messages as USB key numbers (HID usages), which the map of keys
   has (window_map.c). For the window (window_system_input.c) and for the settings window, where a player presses the key
   that they want (port/runtime/windows/settings_keys.c). */
#ifndef PORT_WINDOW_SYSTEM_KEYS_H
#define PORT_WINDOW_SYSTEM_KEYS_H

/* a key's scan code (set 1, as the key messages give it) to its USB HID usage */
static const unsigned char port_system_keys[0x5a] = {
	/* 0x00: unused, escape, 1-0, minus, equals, backspace, tab */
	0, 41, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 45, 46, 42, 43,
	/* 0x10: q-p, brackets, enter, left control, a, s */
	20, 26, 8, 21, 23, 28, 24, 12, 18, 19, 47, 48, 40, 224, 4, 22,
	/* 0x20: d-l, semicolon, apostrophe, grave, left shift, backslash, z-v */
	7, 9, 10, 11, 13, 14, 15, 51, 52, 53, 225, 49, 29, 27, 6, 25,
	/* 0x30: b, n, m, comma, period, slash, right shift, keypad *, left alt, space, caps lock, f1-f5 */
	5, 17, 16, 54, 55, 56, 229, 85, 226, 44, 57, 58, 59, 60, 61, 62,
	/* 0x40: f6-f10, pause, scroll lock, keypad 7-9, -, 4-6, +, 1 */
	63, 64, 65, 66, 67, 72, 71, 95, 96, 97, 86, 92, 93, 94, 87, 89,
	/* 0x50: keypad 2, 3, 0, period, alt+print screen, unused, key by a short left shift, f11, f12, keypad = */
	90, 91, 98, 99, 70, 0, 100, 68, 69, 103};

/* Return the USB HID usage for an extended scan code, or 0 if unknown.
   The extended bit in a Windows message distinguishes keys with the same scan code,
   such as right Control (extended) and left Control (plain). */
static unsigned port_system_extended_key(unsigned code)
{
	switch (code)
	{
	case 0x1c: return 88;  /* keypad enter */
	case 0x1d: return 228; /* right control */
	case 0x35: return 84;  /* keypad divide */
	case 0x36: return 229; /* right shift, on some layouts */
	case 0x37: return 70;  /* print screen */
	case 0x38: return 230; /* right alt */
	case 0x45: return 83;   /* num lock (its plain code is pause's) */
	case 0x46: return 72;  /* pause with control */
	case 0x47: return 74;  /* home */
	case 0x48: return 82;  /* up */
	case 0x49: return 75;  /* page up */
	case 0x4b: return 80;  /* left */
	case 0x4d: return 79;  /* right */
	case 0x4f: return 77;  /* end */
	case 0x50: return 81;  /* down */
	case 0x51: return 78;  /* page down */
	case 0x52: return 73;  /* insert */
	case 0x53: return 76;  /* delete */
	case 0x5b: return 227; /* left system key */
	case 0x5c: return 231; /* right system key */
	case 0x5d: return 101; /* menu key */
	default: return 0;
	}
}

/* Return the USB HID usage for a plain scan code past port_system_keys, or 0 if unknown.
   F13 to F24 and the extra keys on Japanese and Brazilian keyboards use the same
   numbers as SDL 2 (window_library.c) so the same key map works with either. */
static unsigned port_system_far_key(unsigned code)
{
	if (code >= 0x64 && code <= 0x6e)
		return code - 0x64 + 104; /* f13 to f23 */
	switch (code)
	{
	case 0x70: return 136; /* katakana, hiragana */
	case 0x73: return 135; /* the key by the right shift (Japanese backslash, Brazilian slash) */
	case 0x76: return 115; /* f24 */
	case 0x79: return 138; /* henkan */
	case 0x7b: return 139; /* muhenkan */
	case 0x7d: return 137; /* yen */
	case 0x7e: return 133; /* the keypad's comma */
	default: return 0;
	}
}

/* the key of a scan code, with or without the extended bit, or 0 */
static unsigned port_system_key_of(unsigned code, int extended)
{
	return extended ? port_system_extended_key(code) : code < sizeof(port_system_keys) ? port_system_keys[code] :
		port_system_far_key(code);
}

#endif
