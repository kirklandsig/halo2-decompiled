#!/bin/sh
# port/link/first_start_tests/zenity.sh: stands in for the desktop's programs, zenity and kdialog. Each start is written
# down, and the answers come from a file, one line for each start except the progress window: a status, and what is written
# out.
here=$(dirname "$0")
# One record for each start: the program's name and its words, a | before each word. The byte 037 and a line end close it:
# Place.asked in common.py splits there, so a word may have line ends in it.
{ printf '%s' "$(basename "$0")"; for word; do printf '|%s' "$word"; done; printf '\037\n'; } >> "$here/asked"
case "$1" in
--progress)
	trap '' TERM # every line is written down until the window closes or the copy ends
	: > "$here/opened"
	while read line; do
		echo "$line" >> "$here/progress"
		if [ "$line" = "$(cat "$here/close" 2> /dev/null)" ]; then
			if [ "$PORT_TEST_CANCEL_RENAME" ]; then
				tries=0
				while [ ! -f "$here/rename" ]; do
					tries=$((tries + 1))
					[ "$tries" -lt 1000 ] || exit 2
					sleep 0.01
				done
			fi
			# The player closes the window at this line. The file closed gets this script's process ID, and stand_in_game.c
			# waits for that process to end (PORT_TEST_CLOSED). mv gives the file its name once the whole ID is in it.
			echo $$ > "$here/closing"
			mv "$here/closing" "$here/closed"
			exit 1
		fi
	done
	exit 0 ;;
esac
answer=$(sed -n 1p "$here/answers")
sed -i 1d "$here/answers"
[ "$answer" ] || exit 1
[ "${answer#* }" != "$answer" ] && printf '%s\n' "${answer#* }"
exit "${answer%% *}"
