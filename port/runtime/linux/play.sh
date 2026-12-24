#!/bin/sh
# port/runtime/linux/play.sh: the start file of the game on a Linux PC, for
# a player who starts it from the file manager or the desktop's menu; the
# Windows PC's is play.cmd (port/window/demo.py --windows-folder).
#
#     play.sh              the game. The first time it asks for the player's
#                          own copy of the game, and remembers it
#     play.sh COPY         the same with COPY: the folder that holds the game's
#                          own maps folder, or the image of the disc
#     play.sh --menu       puts the game into the desktop's menu, so the next
#                          start is there
#
# It lies beside the game's program, halo2-port, and check-pc.sh
# (port/link/player_folder.py makes such a folder).
#
# The copy: the word it was started with, else HALO2_PORT_DRIVE_D's folder,
# else the folder this file is in when the maps folder is there; else the
# program takes the one of last time, or asks for one.
#
# The game's own settings (the HALO2_PORT_ names) are left as they are where
# they are set, in the environment or in the player's settings file; the ones
# below are what a player wants and the program does not do by itself: a
# window, the graphics card, the sound. HALO2_PORT_FILE_FIRST names those that
# this file chose, so that the program puts the settings file before them.
#
# With no terminal everything it says is a message window. When the program
# cannot start, or has no window to open, check-pc.sh says why.
#
# A build with a name (such as "test build 5"): the program has it, and says it
# first in its log (port/link/data_folder.c). The script that makes the folder
# writes the same name into the line below. When the two differ, one of the
# files is another version's that stayed in the folder, so the game is not
# started and the player is told.

build=
title="Halo 2 (native port)"
here=$(dirname "$(readlink -f "$0")")
program=$here/halo2-port

# whether somebody reads the lines: a terminal, a pipe or a file, but not the
# one in which older desktops collect every program's
read_by_somebody()
{
	case $(readlink "/proc/$$/fd/2") in
	*/.xsession-errors*) return 1 ;;
	esac
	[ -t 2 ] || [ -p /dev/stderr ] || [ -f /dev/stderr ]
}

say()
{
	printf '%s\n' "$1" >&2
	read_by_somebody && return
	[ "$DISPLAY$WAYLAND_DISPLAY" ] || return
	if command -v zenity > /dev/null
	then
		zenity --error --no-markup --width=520 --title="$title" --text="$1"
	elif command -v kdialog > /dev/null
	then
		kdialog --title "$title" --error "$1"
	elif command -v xmessage > /dev/null
	then
		xmessage -center "$(printf '%s\n' "$1" | fold -s -w 72)"
	fi > /dev/null 2>&1
}

# the folder of the saves, as the runtime finds it (port/runtime/paths.c): in
# the user's home, or beside the program for a user with none
home=${HOME:-$(getent passwd "$(id -u)" 2> /dev/null | cut -d : -f 6)}
case ${XDG_DATA_HOME:-} in
/*) shares=$XDG_DATA_HOME ;;
*) shares=${home:-$here}/.local/share ;;
esac
# With a folder named drives beside this file they are in that one: two
# copies of the game that run at once on one PC need one each
drives=$shares/halo2-port
[ -d "$here/drives" ] && drives=$here/drives

# ---- the player's settings file, by the game's own rules
# (port/runtime/settings.c; settings_test.py holds the two against each
# other, and this part is the same in play.sh and check-pc.sh) ----

# the value of the last line for a name, or nothing
in_file()
{
	[ "$settings" ] && [ -f "$settings" ] && [ -r "$settings" ] || return 0
	case $(od -An -tx1 -N2 "$settings" | tr -d ' ') in
	fffe | feff) iconv -f UTF-16 -t UTF-8 "$settings" ;;
	*) cat "$settings" ;;
	esac 2> /dev/null | LC_ALL=C awk -v name="$1" '
		NR == 1 { sub(/^\357\273\277/, "") }
		{
			count = split($0, parts, "\r")
			for (i = 1; i <= count; i++) {
				line = parts[i]
				gsub(/^[ \t]+|[ \t]+$/, "", line)
				at = index(line, "=")
				left = substr(line, 1, at - 1)
				sub(/[ \t]+$/, "", left)
				if (!at || left != name)
					continue
				value = substr(line, at + 1)
				sub(/^[ \t]+/, "", value)
				mark = substr(value, 1, 1)
				if (length(value) > 1 && (mark == "\"" || mark == "\047") && mark == substr(value, length(value)))
					value = substr(value, 2, length(value) - 2)
			}
		}
		END { print value }'
}

# a folder or a file: the name in the environment, else the settings file's
place()
{
	eval "named=\${$1:-}"
	[ "$named" ] && { printf '%s\n' "$named"; return; }
	named=$(in_file "$1")
	case $named in
	'' | /*) ;;
	\~ | \~/*) named=$home${named#?} ;;
	*) named=${settings%"${settings##*/}"}$named ;;
	esac
	printf '%s\n' "$named"
}

# the file is where the saves are when nothing in it says otherwise
settings=${HALO2_PORT_SETTINGS_FILE:-${HALO2_PORT_ROOT:-$drives}/settings.txt}
[ "$settings" = 0 ] && settings=
# (for the step that keeps a log, which port/link/player_folder.py puts in)
saves=$(place HALO2_PORT_ROOT)
[ "$saves" ] || saves=$drives

entry=$shares/applications/halo2-port.desktop
write_entry()
{
	# a name in the entry's command: within quotation marks, where four
	# letters have a backslash before them; then every backslash twice, as
	# in any text of such a file, and a per cent sign twice. (sh in front:
	# some desktops look for the program by its name as it is written here)
	command=$(printf '%s' "$here/play.sh" | sed 's/[\\"`$]/\\&/g; s/\\/\\\\/g; s/%/%%/g')
	mkdir -p "$shares/applications" && cat > "$entry" << END
[Desktop Entry]
Type=Application
Name=$title
Comment=The game in its window
Exec=sh "$command"
Terminal=false
Categories=Game;
END
}

if [ "${1:-}" = --menu ]
then
	if write_entry
	then
		echo "The game is in the desktop's menu now, under its games. (To take it out again, delete $entry.)"
		exit 0
	fi
	say "The game could not be put into the desktop's menu: $shares/applications cannot be written to. Give your account the right to write there and try again. play.sh starts the game without the menu too."
	exit 1
fi

# The game's folder was moved since it was put into the menu: the entry
# starts a file that is gone, and a desktop says nothing about that. So it
# gets this place. (An entry whose file is there stays: another copy's)
if [ -f "$entry" ]
then
	there=$(sed -n 's/^Exec=sh "\(.*\)"$/\1/p' "$entry" | sed 's/%%/%/g; s/\\\\/\\/g; s/\\\([\\"`$]\)/\1/g')
	[ "$there" ] && [ ! -e "$there" ] && write_entry 2> /dev/null
fi

# a setting that nobody has made in the environment. A settings file of the
# player's goes before it too: HALO2_PORT_FILE_FIRST names what this file chose
choose()
{
	eval "[ \"\${$1:-}\" ]" && return
	eval "$1=\$2"
	HALO2_PORT_FILE_FIRST="${HALO2_PORT_FILE_FIRST:+$HALO2_PORT_FILE_FIRST }$1"
	export "$1" HALO2_PORT_FILE_FIRST
}
[ -d "$here/drives" ] && choose HALO2_PORT_ROOT "$here/drives"
# the program takes the folder or the disc's image, or says what is wrong with
# it and asks for another; without a name it knows the one of last time
if [ "${1:-}" ]
then
	case $1 in
	/*) HALO2_PORT_DRIVE_D=ask:$1 ;;
	*) HALO2_PORT_DRIVE_D=ask:$PWD/$1 ;;
	esac
	export HALO2_PORT_DRIVE_D
elif ls "$here" | grep -qi '^maps$'
then
	choose HALO2_PORT_DRIVE_D "ask:$here"
else
	choose HALO2_PORT_DRIVE_D ask
fi
choose HALO2_PORT_WINDOW 1
# with no window to open the program says why and ends (status 4, below)
choose HALO2_PORT_WINDOW_NEEDED 1
choose HALO2_PORT_WINDOW_TITLE_RATE 1
choose HALO2_PORT_GRAPHICS vulkan
choose HALO2_PORT_SOUND_OUTPUT auto

if [ ! -e "$program" ]
then
	say "The game's program, halo2-port, is not beside play.sh. Unpack the whole folder and start it there."
	exit 1
fi
# whether the program is this file's build: its name stands in it
if [ "$build" ]
then
	other=$(LC_ALL=C grep -a -o 'port build: [A-Za-z0-9][A-Za-z0-9 .()-]*' "$program" 2> /dev/null | sed -n '1s/^port build: //p')
	if [ "$other" != "$build" ]
	then
		words="Your profile and your saves are not in this folder, and the new one finds them."
		[ -d "$here/drives" ] && words="Your profile and your saves are in the folder drives: move it there first."
		say "The game's program in this folder, halo2-port, is not the one of $build${other:+: it is of $other}. One of the files here stayed from another version, so the game was not started. Unpack the whole file you downloaded into a new folder and start play.sh there. $words"
		exit 1
	fi
	read_by_somebody && printf '%s\n' "Halo 2, the native port: $build." >&2
fi
# (some ways of unpacking lose the mark of a program)
[ -x "$program" ] || chmod u+x "$program" 2> /dev/null

# 126 and 127: the kernel or the loader could not start it; 4, its own: it
# had no window to open
"$program"
status=$?
case $status in
4 | 99 | 126 | 127)
	# (99 is a fault, which the log has. One of them the check knows more of:
	# a window library that is made on SDL 3 ends the program where that lacks)
	if [ $status = 99 ] && ! grep -qs 'Failed loading SDL3 library' "$saves/log.txt"
	then
		:
	elif [ -r "$here/check-pc.sh" ]
	then
		# (it knows the copy of last time by itself)
		case $HALO2_PORT_DRIVE_D in ask*) HALO2_PORT_DRIVE_D= ;; esac
		sh "$here/check-pc.sh" "$program"
	else
		say "The game's program does not start on this PC (status $status). check-pc.sh, which says why, is not beside play.sh: unpack the whole folder again and start play.sh there."
	fi
	;;
esac
exit $status
