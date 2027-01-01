#!/bin/sh
# port/runtime/linux/play.sh: the start file of the game on a Linux PC, for
# a player who starts it from the file manager or the desktop's menu; the
# Windows PC's is play.cmd (port/runtime/windows).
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
# To follow a launch, start at the call to find_settings. The code after
# choose selects the game copy and sets defaults. The command after
# trap ':' TERM runs the game. The case below it handles the exit status.
#
# COPY replaces HALO2_PORT_DRIVE_D in the environment. Without COPY,
# keep a nonempty value from the environment. If there is none, choose
# this folder when it contains maps, or the folder "game files" in it when
# the files of a disc image were all copied there. Otherwise ask the
# program to use the last copy or ask the player for one.
#
# The program gives the settings file precedence over HALO2_PORT_DRIVE_D
# when its value is ask or HALO2_PORT_FILE_FIRST lists its name.
# COPY leaves that list intact, so a name already on it still counts.
#
# For the game copy and other defaults such as the window, graphics
# card and sound, choose keeps a nonempty environment value. It adds
# each name it sets to HALO2_PORT_FILE_FIRST so the player's settings
# file takes precedence over those defaults.
#
# With nobody reading its lines it tries a message window. When the program
# cannot start, or has no window to open, check-pc.sh says why. After a game
# that had no sound or no music, or that could not use a map pack or something
# of the player's settings file, one message says so (after_game).
#
# For a named build the program uses the label "port build: " followed by
# the build name (such as "test build 5"). The script that makes the folder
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

# Write the message to standard error. If nobody reads it and a display
# is available, try a message window too. The optional command in apart
# starts the viewer in a separate group.
apart=
say()
{
	printf '%s\n' "$1" >&2
	read_by_somebody && return
	[ "$DISPLAY$WAYLAND_DISPLAY" ] || return
	# the desktop's own kind first, as for the program's messages (port/runtime/player.c)
	case ${XDG_CURRENT_DESKTOP:-} in *KDE*) viewers='kdialog zenity' ;; *) viewers='zenity kdialog' ;; esac
	for viewer in $viewers xmessage
	do
		command -v $viewer > /dev/null || continue
		case $viewer in
		zenity) $apart zenity --error --no-markup --width=520 --title="$title" --text="$1" ;;
		kdialog) $apart kdialog --title "$title" --error "$1" ;;
		xmessage) $apart xmessage -center -title "$title" "$(printf '%s\n' "$1" | fold -s -w 72)" ;;
		esac > /dev/null 2>&1
		return
	done
}

# The default saves folder, as the runtime finds it (port/runtime/paths.c).
# Use XDG_DATA_HOME if it is an absolute path. Otherwise use .local/share
# in the user's home, or beside the program for a user with none.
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
setting_path()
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

# Find settings.txt under HALO2_PORT_ROOT from the environment or in
# the default saves folder. HALO2_PORT_SETTINGS_FILE names another file
# or disables it with 0. A root set inside the file moves the saves
# and leaves the settings file where it is.
find_settings()
{
	settings=${HALO2_PORT_SETTINGS_FILE:-${HALO2_PORT_ROOT:-$drives}/settings.txt}
	[ "$settings" = 0 ] && settings=
}

find_settings
# The folder of the saves and of log.txt: HALO2_PORT_ROOT from the environment
# or the settings file, else the default. The step that keeps a log, which
# port/link/player_folder.py puts in, uses it too.
saves=$(setting_path HALO2_PORT_ROOT)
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
	entry_script=$(sed -n 's/^Exec=sh "\(.*\)"$/\1/p' "$entry" | sed 's/%%/%/g; s/\\\\/\\/g; s/\\\([\\"`$]\)/\1/g')
	[ "$entry_script" ] && [ ! -e "$entry_script" ] && write_entry 2> /dev/null
fi

# Set and export the setting $1 to $2, unless the environment has a nonempty
# value for it. Add its name to HALO2_PORT_FILE_FIRST, so that the player's
# settings file goes before this choice too.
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
# (a copy that was broken off has the note: port/runtime/game_files.h)
elif ls "$here/game files" 2> /dev/null | grep -qi '^maps$' && [ ! -e "$here/game files/copy-begun.txt" ]
then
	choose HALO2_PORT_DRIVE_D "ask:$here/game files"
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
# If this script has a build name, check it against the name in the
# program. A script without a build name skips the check.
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

# ---- after the game ----

# Check whether this game creates a log with a different inode number (ls -i).
# This misses a log that reuses an empty file or one that cannot be renamed.
log=$saves/log.txt
log_before=$(ls -i "$log" 2> /dev/null)
kept_a_log()
{
	[ -r "$log" ] && [ "$(ls -i "$log")" != "$log_before" ]
}

# Tell the player if the log records more stops than recoveries and return
# what say returns. The watch records up to 20 stops. It reports a stop
# after 10 checks with no new picture, normally one check per second.
# Fail without a word if no stop remains unmatched or this game kept no log,
# so the caller can say something else.
# port/link/standstill.c writes the two lines looked for. A player ends such a
# game by Ctrl+C, in the desktop's list of programs or by force.
told_of_standstill()
{
	kept_a_log && [ "$(grep -a -c '^port link: no new picture for ' "$log")" -gt \
		"$(grep -a -c '^port link: a new picture again, after ' "$log")" ] || return
	say "The game had shown no new picture for a while when it was ended. To ask for help, start make-report.sh and send the file it makes, report.txt: it says where the game was."
}

# what the game's log says of one thing: the heading $1, then the lines that
# fit the pattern $2, each once and $most at most (after_game sets it), without
# the words that say which part of the program wrote them, and then how many
# more there are. Nothing where no line fits
part()
{
	lines=$(grep -a "$2" "$log" | awk '!said[$0]++' |
		sed 's/^sound: music: //; s/^sound: //; s/^port runtime: map packs: fault: //
			s/^port runtime: settings: //; s/^port window: map: //')
	[ "$lines" ] || return
	printf '%s\n' "$1"
	printf '%s\n' "$lines" | awk -v most="$most" '
		NR <= most { print }
		END { if (NR > most) print (most > 0 ? "and " NR - most " more" : NR == 1 ? "1 line" : NR " lines") " in the game\047s log" }'
	echo
}

# Show one message about problems the player can fix before the next
# game if nobody reads standard error. Skip it unless HALO2_PORT_FILE_FIRST
# lists HALO2_PORT_WINDOW. The launcher adds that name when it supplies
# the setting. The caller can also supply the list.
# The Windows message uses the same log lines (port/runtime/launch_windows.c).
# Run the viewer in the background so the script can end while the
# message stays open.
after_game()
{
	read_by_somebody && return
	case " ${HALO2_PORT_FILE_FIRST:-} " in *" HALO2_PORT_WINDOW "*) ;; *) return ;; esac
	kept_a_log || return
	silent=', using silence\|silence, as no way to the speakers opened'
	[ "$(grep -a -c 'output: no sound device now' "$log")" -le "$(grep -a -c 'output: a sound device opened' "$log")" ] ||
		silent="$silent\\|output: no sound device now"
	# a small display has room for some 30 lines of 75 letters in such a window,
	# and its button is below them. Where GNOME is set to larger letters there is
	# room for fewer. With more to say there is less of each thing, and at last
	# only how many lines the log has of it
	larger=$(gsettings get org.gnome.desktop.interface text-scaling-factor 2> /dev/null)
	room() { LC_ALL=C awk -v usual="$1" -v larger="${larger:-1}" 'BEGIN { print int(usual / (larger > 1 ? larger : 1)) }'; }
	rows=$(room 30)
	letters=$(room 75)
	for most in 5 4 3 2 1 0
	do
		words=$(
			part "The game had no sound as it ended:" "$silent"
			part "The game had no music:" 'music is silent'
			part "What is wrong with your map packs:" '^port runtime: map packs: fault: '
			part "What the game could not use of your settings file:" '^port runtime: settings: '
			part "What it could not use of your own keys in that file:" '^port window: map: "'
			part "What was wrong with your file of keys:" '^port window: map: the file '
			echo "The game's log: $log"
		)
		[ "$(printf '%s\n' "$words" | fold -s -w "$letters" | wc -l)" -gt "$rows" ] || break
	done
	[ "$words" = "The game's log: $log" ] && return
	# (exec: whoever reads what this file writes is not kept waiting either)
	(exec < /dev/null > /dev/null 2>&1; say "$words") &
}

# When a program is ended for want of memory, many desktops (systemd's rule for
# each start of a program) ask all that was started with it to end too: this
# file stays to say why the game is gone
trap ':' TERM
# 126 and 127: the kernel or the loader could not start it; 4, its own: it
# had no window to open; 137: it was ended by force, and could not say so itself
"$program"
status=$?
case $status in
0)
	after_game
	;;
130)
	# (its window's close or Ctrl+C)
	told_of_standstill || after_game
	;;
5)
	# (asked to end, by the desktop's list of programs for one: port/link/time_limit.c)
	told_of_standstill
	;;
4 | 99 | 126 | 127)
	# (99 can mean a fault or a call to a missing function. The check knows
	# more about one fault: a window library that is made on SDL 3 ends the
	# program where that lacks)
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
137)
	# (try to put the message in a group of its own so it can stay open
	# when the desktop asks the game's group to end)
	group="systemd-run --user --scope --quiet --collect"
	$group true 2> /dev/null && apart=$group
	told_of_standstill ||
		say "The game was ended by force. If that was not you, the PC most likely had no memory left: close other programs, a web browser first, and start the game again. If its picture stood still, wait 15 seconds the next time before you end it: then its log says where it was."
	;;
esac
exit $status
