#!/bin/sh
# port/runtime/linux/play.sh: the start file of the game on a Linux PC, for
# a player who starts it from the file manager or the desktop's menu; the
# Windows PC's is play.cmd (port/window/demo.py --windows-folder).
#
#     play.sh              the game, with the folder of the player's own files
#                          that is named below
#     play.sh FOLDER       the same with FOLDER: the one that holds the game's
#                          own maps folder. It is kept for the next time
#     play.sh --menu       puts the game into the desktop's menu, so the next
#                          start is there
#
# It lies beside the game's program, halo2-port, and check-pc.sh
# (port/runtime/linux/folder.py makes such a folder).
#
# The folder: the word it was started with, else HALO2_PORT_DRIVE_D's, else
# the one of last time (data-folder.txt, beside the saves), else the folder
# this file is in when the maps folder is there; else it asks for one, and
# says so first when the one of last time is gone.
#
# The game's own settings (the HALO2_PORT_ names) are left as they are where
# they are set; the ones below are what a player wants and the program does
# not do by itself: a window, the graphics card, the sound.
#
# With no terminal everything it says is a message window. When the program
# cannot start, or has no window to open, check-pc.sh says why.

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
saves=${HALO2_PORT_ROOT:-$shares/halo2-port}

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
	say "The game could not be put into the desktop's menu: $shares/applications cannot be written to."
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

# a folder as the game wants it: the one that holds the maps folder. Of the
# maps folder itself it is the one above
folder_of()
{
	[ -d "$1" ] || return 1
	folder=$(cd "$1" 2> /dev/null && pwd) || return 1
	if ls "$folder" 2> /dev/null | grep -qi '^maps$'
	then
		data=$folder
	elif basename "$folder" | grep -qi '^maps$'
	then
		data=$(dirname "$folder")
	else
		return 1
	fi
}

data=
last=
[ -r "$saves/data-folder.txt" ] && last=$(cat "$saves/data-folder.txt")
given=${1:-${HALO2_PORT_DRIVE_D:-}}
if [ "$given" ]
then
	if ! folder_of "$given"
	then
		say "There is no maps folder in $given. Start the game with the folder that holds the maps folder of your own copy of the game."
		exit 1
	fi
elif [ "$last" ] && folder_of "$last"
then
	:
elif folder_of "$here"
then
	:
else
	[ "$last" ] && say "Your copy of the game is not where it was last time: there is no maps folder in $last now. If it is on a disk that is not connected, connect that and start the game again. If you moved it, give its new place."
	asked=
	if [ "$DISPLAY$WAYLAND_DISPLAY" ]
	then
		if command -v zenity > /dev/null
		then
			asked=$(zenity --file-selection --directory --title="Your copy of the game: the folder that holds its maps folder" 2> /dev/null) || exit 1
		elif command -v kdialog > /dev/null
		then
			asked=$(kdialog --title "Your copy of the game: the folder that holds its maps folder" --getexistingdirectory "${HOME:-/}" 2> /dev/null) || exit 1
		fi
	fi
	if ! folder_of "$asked"
	then
		if [ "$asked" ]
		then
			say "There is no maps folder in $asked. Start the game again and choose the folder that has the maps folder of your own copy in it."
			exit 1
		fi
		say "The game needs the files of your own copy. Start it once in a terminal with the folder that holds the copy's maps folder: sh play.sh /path/to/copy. It is remembered."
		exit 1
	fi
fi
# (written only when it is another one: a full disk would leave the file empty)
[ "$data" = "$last" ] || { mkdir -p "$saves" && printf '%s\n' "$data" > "$saves/data-folder.txt"; } 2> /dev/null

HALO2_PORT_DRIVE_D=$data
HALO2_PORT_WINDOW=${HALO2_PORT_WINDOW:-1}
# with no window to open the program says why and ends (status 4, below)
HALO2_PORT_WINDOW_NEEDED=${HALO2_PORT_WINDOW_NEEDED:-1}
HALO2_PORT_WINDOW_TITLE_RATE=${HALO2_PORT_WINDOW_TITLE_RATE:-1}
HALO2_PORT_GRAPHICS=${HALO2_PORT_GRAPHICS:-vulkan}
HALO2_PORT_SOUND_OUTPUT=${HALO2_PORT_SOUND_OUTPUT:-auto}
export HALO2_PORT_DRIVE_D HALO2_PORT_WINDOW HALO2_PORT_WINDOW_NEEDED HALO2_PORT_WINDOW_TITLE_RATE HALO2_PORT_GRAPHICS HALO2_PORT_SOUND_OUTPUT
# the player's own copy of the game's executable, for the first level
if [ -z "${HALO2_PORT_XBE:-}" ] && [ -r "$data/default.xbe" ]
then
	HALO2_PORT_XBE=$data/default.xbe
	export HALO2_PORT_XBE
fi

if [ ! -e "$program" ]
then
	say "The game's program, halo2-port, is not beside play.sh. Unpack the whole folder and start it there."
	exit 1
fi
# (some ways of unpacking lose the mark of a program)
[ -x "$program" ] || chmod u+x "$program" 2> /dev/null

# 126 and 127: the kernel or the loader could not start it; 4, its own: it
# had no window to open
"$program"
status=$?
case $status in
4 | 126 | 127)
	if [ -r "$here/check-pc.sh" ]
	then
		sh "$here/check-pc.sh" "$program" "$data"
	else
		say "The game's program does not start on this PC (status $status)."
	fi
	;;
esac
exit $status
