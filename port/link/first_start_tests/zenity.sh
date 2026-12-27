#!/bin/sh
# port/link/first_start_tests/zenity.sh: stands in for the desktop's programs, zenity and kdialog. Each start is written
# down, and the answers come from a file, one line for each start except the progress window: a status, and what is written
# out.
here=$(dirname "$0")
{ printf '%s' "$(basename "$0")"; for word; do printf '|%s' "$word"; done; printf '\037\n'; } >> "$here/asked"
case "$1" in
--progress)
	trap '' TERM # every line is written down until the window closes or the copy ends
	: > "$here/opened"
	while read line; do
		echo "$line" >> "$here/progress"
		if [ "$line" = "$(cat "$here/close" 2> /dev/null)" ]; then
			# The player closes the window at this line. The file has the whole number as soon as it has its name.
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
