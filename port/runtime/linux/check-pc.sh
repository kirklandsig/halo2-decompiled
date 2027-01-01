#!/bin/sh
# port/runtime/linux/check-pc.sh: the first thing a player starts on a Linux
# PC. It looks at what the port needs from the PC, says in plain words what
# passed, what did not and what to install, and leaves the same words in one
# short text file, pc-check.txt, which the player can send.
#
#     sh check-pc.sh                      what the PC has; whether the game's
#                                         program beside this file, halo2-port,
#                                         starts on it; and the player's own
#                                         copy of the game that the program
#                                         remembers (or HALO2_PORT_DRIVE_D's)
#     sh check-pc.sh PROGRAM              the same with another program
#     sh check-pc.sh PROGRAM FOLDER       and with the folder that holds
#                                         another maps folder
#     sh check-pc.sh --report ...         the same check, and with its text the
#                                         last games' logs, the settings and
#                                         the build in one file to send,
#                                         report.txt. make-report.sh, for a
#                                         double click, does this
#
# Why a script of the shell. The port is a 32-bit program, and most of what
# can be missing on a 64-bit desktop is the 32-bit half of its libraries: a
# program of the port's own would not start just where the check is needed.
# This one uses the shell and the small programs every system has.
#
# What it needs to know of the port: the libraries the game's program is
# linked with (port/link.py), and the ones it opens as it runs: the window's
# (port/window/window_library.c), the graphics driver's loader
# (port/graphics/graphics_vulkan.c), the sound's (port/sound/pulse.c,
# alsa.c) and the music's (port/sound/music_linux.c). A library is looked for
# as the system's loader does it, in the loader's own list (ldconfig -p), and
# only its 32-bit form counts.
#
# What the text file may hold. No user name, computer name, address or
# folder, and nothing out of the game's files. Every line is a text of this
# file with numbers, a library's name, a build's name or the system's own name
# in it. Two things are the game program's own words: the lines on map packs,
# without the folder that a fault's line ends with (tell_packs), and the kind of
# a crash, which its log names (look_at_saves).
#
# report.txt holds lines of the game's log, and those name folders. What may
# not be in it, who the player is, goes out by the rules of
# windows/report_names.h, report_numbers.h and report_lines.h (start at clean
# in the last): names_out below is the same in awk, and
# port/runtime/report_cases.py has the lines both are held to. Large and small
# letters are taken for the same in plain letters only.
#
# Each step is a function that adds its lines to the text; the last part of
# this file calls them in their order.
#
# Started with no terminal (a double click in a file manager), it shows its
# words in a message window. It ends with 0 when all passed, 1 when
# something did not. With --report it ends with 0 when report.txt was written
# and 1 when it was not, whatever the check found.
#
# For the test (port/runtime/linux/check_pc_checks.py): PORT_PC_CHECK_ROOT is a folder
# that stands in front of every place of the system's; the text says so.

root=${PORT_PC_CHECK_ROOT:-}
whole=
[ "${1:-}" = --report ] && whole=1 && shift
program=${1:-}
data=${2:-}
report=
# what the game's program says of the player's copy and map packs. It names
# folders, so it is for the screen and the message window, and for no file to send
said=
failures=0
packages=
program_output=
look_told=
# the system's small programs in one language, and its folders for them
LC_ALL=C
export LC_ALL
PATH=$PATH:/usr/sbin:/sbin
newline='
'
# a double click gives no words: the program is the one beside this file
# (port/runtime/linux/folder.py puts it there)
own=$(dirname "$(readlink -f "$0")")
beside=$own/halo2-port
[ -z "$program" ] && [ -e "$beside" ] && program=$beside
# The build's name in the program ($build), and the one in play.sh ($start_build)
# when the program is the one beside this file, which play.sh starts. play.sh
# has the reason
build=
start_build=
if [ "$program" ] && [ -r "$program" ]
then
	build=$(grep -a -o 'port build: [A-Za-z0-9][A-Za-z0-9 .()-]*' "$program" | sed -n '1s/^port build: //p')
	[ "$(readlink -f "$program")" = "$(readlink -f "$beside")" ] && [ -r "$own/play.sh" ] &&
		start_build=$(sed -n "s/^build='\\([A-Za-z0-9][A-Za-z0-9 .()-]*\\)'\$/\\1/p" "$own/play.sh" | head -n 1)
fi

# ---- the text ----

put()
{
	report=$report$1$newline
}

part()
{
	put ""
	put "$1"
}

# one line: its label, its words, wrapped after the label
line()
{
	put "$(printf '%s\n' "$2" | fold -s -w 74 | {
		label=$1
		while IFS= read -r words
		do
			printf '  %-14s %s\n' "$label" "${words% }"
			label=
		done
	})"
}

passed() { line "passed" "$1"; }
to_know() { line "to know" "$1"; }
not_checked() { line "not checked" "$1"; }
failed()
{
	failures=$((failures + 1))
	line "DID NOT PASS" "$1"
}

# Adds the package that brings a missing library to $packages, once. $1 says what
# is missing, for a system of no known family. $2 to $5 are the package's names
# on Debian, Fedora, Arch and openSUSE. With an empty name nothing is added. On a
# release that has given up such libraries ($gone) it sets $unmet instead.
want()
{
	case $family in
	debian) name=$2 ;;
	fedora) name=$3 ;;
	arch) name=$4 ;;
	suse) name=$5 ;;
	*) name=$1 ;;
	esac
	[ "$name" ] || return
	# (a name the release does not have would stop the whole command)
	[ "$gone" ] && unmet=1 && return
	case " $packages " in
	*" $name "*) ;;
	*) packages="$packages${packages:+ }$name" ;;
	esac
}

# ---- what every step uses ----

# Whether the file $1 is a 32-bit library for an x86 processor. Its first twenty
# bytes say so: the fifth is 01 for a 32-bit one, and the nineteenth is 03 for
# this processor's. (The x32 ones of a developer's PC have the 01 too)
is_32()
{
	[ -r "$1" ] && [ "$(head -c 20 "$1" | od -An -tx1 | tr -d ' \n' | cut -c 1-10,37-40)" = 7f454c46010300 ]
}

listed=$(ldconfig -p 2> /dev/null)

# where the 32-bit form of a library is; nothing where it is not
find_32()
{
	{
		printf '%s\n' "$listed" | sed -n "s|^[[:space:]]*$1 (.*) => ||p"
		for folder in /lib/i386-linux-gnu /usr/lib/i386-linux-gnu /usr/lib32 /lib32 /usr/lib /lib
		do
			echo "$folder/$1"
		done
	} | while IFS= read -r place
	do
		if is_32 "$root$place"
		then
			printf '%s\n' "$place"
			break
		fi
	done
}

# Whether a library the game opens as it runs is here in its 32-bit form, with
# everything it needs in turn. Leaves its file in $place, and in $lacks the
# libraries it needs that are not here. Both are empty when the library itself is
# not here. Where no 32-bit program starts, only the library itself is looked for.
opens()
{
	place=$(find_32 "$1")
	lacks=
	[ "$place" ] || return 1
	[ "$runs" ] || return 0
	# (some loaders list what is missing, others end at the first with an error)
	lacks=$("$root$loader" --list "$root$place" 2>&1 | sed -n 's/^[[:space:]]*\([^ ]*\) => not found.*/\1/p; s/.*error while loading shared libraries: \([^ :]*\): .*/\1/p' | sort -u | tr '\n' ' ' | sed 's/ $//')
	[ -z "$lacks" ]
}

# ---- the steps, each a part of the text ----

# Reads what the system says of itself (etc/os-release). Sets $family, the kind of
# its packages (debian, fedora, arch, suse, or nothing for any other), $system_ids,
# its ID and those it is like, $release, its ID, number and code names, $system,
# its name for the text, and $gone, 1 on a release that has given up 32-bit
# libraries. $unmet and $aur, which later steps fill, are empty after it
know_system()
{
	family=
	release=
	system="this system"
	if [ -r "$root/etc/os-release" ]
	then
		system_ids=$(sed -n 's/^ID=//p; s/^ID_LIKE=//p' "$root/etc/os-release" | tr -d "\"'" | tr '\n' ' ')
		# The system's ID, its release's number, the code name of the system it
		# was built on and its own code name, as far as the file has them, with a
		# space after each: "linuxmint 22 noble wilma "
		release=$(sed -n 's/^ID=/1/p; s/^VERSION_ID=/2/p; s/^UBUNTU_CODENAME=/3/p; s/^DEBIAN_CODENAME=/3/p; s/^VERSION_CODENAME=/4/p' \
			"$root/etc/os-release" | tr -d "\"'" | sort | cut -c 2- | tr '\n' ' ')
		system=$(sed -n 's/^PRETTY_NAME=//p' "$root/etc/os-release" | tr -d "\"'" | tr -cd 'A-Za-z0-9 ./()+-' | cut -c 1-60)
		case " $system_ids " in
		*" debian "* | *" ubuntu "*) family=debian ;;
		*" fedora "* | *" rhel "*) family=fedora ;;
		*" arch "*) family=arch ;;
		*suse*) family=suse ;;
		esac
	fi
	# The releases that have given up most 32-bit libraries, or all of them: Red
	# Hat's 10 and its like, and openSUSE Leap 16. No command brings them there
	gone=
	unmet=
	case "$family $release" in
	"fedora fedora "*) ;;
	"fedora "[a-z]*" "1[0-9]* | "suse opensuse-leap 16"*) gone=1 ;;
	esac
	# the packages that Arch's own lists do not have, but its users' (the AUR)
	aur=
}

look_at_system()
{
	part "The system"
	machine=$(uname -m)
	case $machine in
	x86_64) passed "A 64-bit system for x86 processors: $system." ;;
	i?86) failed "This is a 32-bit system. The game's graphics memory lies above the addresses it gives a program: the game needs a 64-bit one." ;;
	*) failed "This PC's processor is no x86 one ($machine), and the game's program is for those: it cannot run here." ;;
	esac
	library=$(getconf GNU_LIBC_VERSION 2> /dev/null | sed -n 's/^glibc //p')
	if [ -z "$library" ]
	then
		failed "This system's C library is not the GNU one, which the game's program needs. The game cannot run here; it runs on the usual desktop systems (Debian, Ubuntu, Fedora, Arch and their like)."
	elif [ "$program" ] && [ -r "$program" ]
	then
		needed=$(grep -a -o 'GLIBC_2\.[0-9]*' "$program" | sed 's/^GLIBC_2\.//' | sort -n | tail -n 1)
		have=$(printf '%s\n' "$library" | sed 's/^2\.\([0-9]*\).*/\1/')
		if [ "${needed:-0}" -gt "${have:-0}" ] 2> /dev/null
		then
			failed "The game's program was made for a newer system: it needs version 2.$needed of the C library, and this system has $library. No package changes that: install a newer release of the system, or ask for a program made on an older one."
		else
			passed "The C library is new enough ($library; the game's program needs 2.${needed:-0})."
		fi
	else
		to_know "The C library is version $library."
	fi
}

look_at_32_bit()
{
	part "32-bit programs"
	loader=/lib/ld-linux.so.2
	runs=
	if [ ! -e "$root$loader" ]
	then
		failed "This system has no 32-bit programs' C library, so the game's program does not start: a terminal says that the file is not there, although it is, and a file manager says nothing."
		want "the 32-bit C library" libc6:i386 glibc.i686 lib32-glibc glibc-32bit
	else
		# a kernel that starts none makes this shell try the file as a script of
		# its own, so any status but 0 says so
		if "$root$loader" --version > /dev/null 2>&1
		then
			passed "32-bit programs start here."
			runs=1
		else
			failed "This system's kernel starts no 32-bit programs. Some systems ship with that switched off: start the PC with ia32_emulation=1 added to the kernel's command line."
		fi
	fi
	# the C++ library and the compiler's support library are in the program itself
	# (port/link.py), so the C library's mathematical part is left
	if [ "$(find_32 libm.so.6)" ]
	then
		passed "The library the game's program is linked with is here in its 32-bit form."
	else
		want libm.so.6 libc6:i386 glibc.i686 lib32-glibc glibc-32bit
		failed "The game's program does not start without this library in its 32-bit form: libm.so.6."
	fi
}

look_at_window()
{
	part "The window"
	# On newer systems SDL 2 is a thin layer over SDL 3. It opens that by its name,
	# so the loader's list of what it needs does not have it, and where it is
	# missing the layer ends the whole program
	if opens libSDL2-2.0.so.0 && { ! grep -q 'libSDL3\.so' "$root$place" || opens libSDL3.so.0; }
	then
		passed "The window library (SDL 2) is here in its 32-bit form."
	elif [ "$(find_32 libSDL2-2.0.so.0)" ] && [ -z "$lacks" ]
	then
		failed "The window library (SDL 2) is here in its 32-bit form, but not SDL 3, which this system's SDL 2 is made on: the game ends as it starts (\"Failed loading SDL3 library\"). The end of this text says what to install."
		want libSDL3.so.0 libsdl3-0:i386 SDL3.i686 lib32-sdl3 libSDL3-0-32bit
	else
		if [ "$lacks" ]
		then
			failed "The 32-bit window library (SDL 2) is here, but not what it needs in turn: $lacks. Without it the game runs with no window: nothing is seen of it."
		else
			failed "The window library (SDL 2) is not here in its 32-bit form. Without it the game runs with no window: nothing is seen of it."
		fi
		want libSDL2-2.0.so.0 libsdl2-2.0-0:i386 libSDL2-2.0.so.0 "" libSDL2-2_0-0-32bit
		case "$family $release" in
		"arch "*) aur="$aur lib32-sdl2-compat" ;;
		# (its package does not ask for the SDL 3 it is made on)
		"suse opensuse-tumbleweed "*) want "" "" "" "" libSDL3-0-32bit ;;
		esac
	fi
	if [ "$DISPLAY$WAYLAND_DISPLAY" ]
	then
		passed "There is a desktop to open a window on."
	else
		failed "This was not started from a desktop: there is no display to open a window on. Start it from the desktop: by a double click, or in a terminal opened there."
	fi
}

# Finds the makers of the graphics cards the kernel lists (class 0x03). Sets
# $nvidia where NVIDIA's own driver runs its card, and puts into $mesa the name
# of the Mesa driver for each other card.
know_cards()
{
	nvidia=
	mesa=
	for card in "$root"/sys/bus/pci/devices/*
	do
		[ -r "$card/class" ] || continue
		case $(cat "$card/class") in
		0x03*) ;;
		*) continue ;;
		esac
		case $(cat "$card/vendor" 2> /dev/null) in
		0x10de) if [ -r "$root/proc/driver/nvidia/version" ]; then nvidia=1; else mesa="$mesa nouveau"; fi ;;
		0x1002) mesa="$mesa radeon" ;;
		0x8086) mesa="$mesa intel" ;;
		esac
	done
}

# Counts the graphics drivers in the lists that they leave for the loader: in
# $drivers those of a card that are here in their 32-bit form, in $software
# those with which the processor draws (lvp), and in $others those with no
# 32-bit form here. NVIDIA's own counts only where it runs its card ($nvidia)
count_drivers()
{
	drivers=0
	software=0
	others=0
	for list in "$root"/usr/share/vulkan/icd.d/*.json "$root"/etc/vulkan/icd.d/*.json "$root"/usr/local/share/vulkan/icd.d/*.json \
		"$root${XDG_DATA_HOME:-$HOME/.local/share}"/vulkan/icd.d/*.json
	do
		[ -r "$list" ] || continue
		driver=$(tr -d '\n' < "$list" | sed -n 's/.*"library_path"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p')
		case $driver in
		"") continue ;;
		/*) if is_32 "$root$driver"; then found=1; else found=; fi ;;
		*/*) if is_32 "$(dirname "$list")/$driver"; then found=1; else found=; fi ;;
		*) found=$(find_32 "$driver") ;;
		esac
		if [ -z "$found" ]
		then
			others=$((others + 1))
		else
			case $driver in
			*lvp*) software=$((software + 1)) ;;
			*nvidia*) [ "$nvidia" ] && drivers=$((drivers + 1)) ;;
			*) drivers=$((drivers + 1)) ;;
			esac
		fi
	done
}

# the package with the driver of each card
want_driver()
{
	if [ "$nvidia" ]
	then
		version=$(sed -n 's/.*Kernel Module[^0-9]*\([0-9][0-9]*\)\..*/\1/p' "$root/proc/driver/nvidia/version" | head -n 1)
		gl=libnvidia-gl-$version:i386
		case " $system_ids " in *" ubuntu "*) ;; *) gl=nvidia-vulkan-icd:i386 ;; esac
		want "the 32-bit form of NVIDIA's driver" "$gl" libGLX_nvidia.so.0 lib32-nvidia-utils ""
		[ "$family" = suse ] && to_know "The card is NVIDIA's: its driver has a package of its own for 32-bit programs, of the same version as the driver."
	fi
	for card in ${mesa:-$([ "$nvidia" ] || echo any)}
	do
		case $card in
		intel) want "the 32-bit Mesa Vulkan drivers" mesa-vulkan-drivers:i386 mesa-vulkan-drivers.i686 lib32-vulkan-intel libvulkan_intel-32bit ;;
		radeon) want "the 32-bit Mesa Vulkan drivers" mesa-vulkan-drivers:i386 mesa-vulkan-drivers.i686 lib32-vulkan-radeon libvulkan_radeon-32bit ;;
		*)
			case $release in
			"opensuse-leap 15"*) to_know "This release has no 32-bit Vulkan driver for a card that is neither AMD's nor Intel's. NVIDIA's own driver has one." ;;
			*) want "the 32-bit Mesa Vulkan drivers" mesa-vulkan-drivers:i386 mesa-vulkan-drivers.i686 lib32-vulkan-nouveau libvulkan_nouveau-32bit ;;
			esac
			;;
		esac
	done
}

look_at_drivers()
{
	if [ $drivers -gt 0 ]
	then
		passed "A graphics card's driver is here in its 32-bit form."
	else
		words="No graphics card's driver is here in its 32-bit form"
		[ $others -gt 0 ] && words="$words ($others in the 64-bit form alone)"
		if [ $software -gt 0 ]
		then
			failed "$words, only the one with which the processor draws, far too slowly to play."
		else
			failed "$words: the processor would draw the game, far too slowly to play."
		fi
		want_driver
	fi
}

# whether this account may use the card
look_at_card_right()
{
	for node in "$root"/dev/dri/renderD*
	do
		[ -e "$node" ] || continue
		if [ -r "$node" ] && [ -w "$node" ]
		then
			passed "Your account may use the graphics card."
		else
			failed "Your account may not use the graphics card: it is not in the group the card's device belongs to (render or video on most systems). Add it with sudo usermod -aG render,video \"\$USER\" in a terminal, then log out and in again."
		fi
		break
	done
}

look_at_graphics()
{
	part "The graphics card"
	know_cards
	if opens libvulkan.so.1
	then
		passed "The graphics drivers' loader (Vulkan) is here in its 32-bit form."
	else
		failed "The graphics drivers' loader (Vulkan) is not here in its 32-bit form: the processor would draw the game, far too slowly to play."
		want libvulkan.so.1 libvulkan1:i386 vulkan-loader.i686 lib32-vulkan-icd-loader libvulkan1-32bit
	fi
	count_drivers
	look_at_drivers
	look_at_card_right
}

# Looks for the decoders of the game's music and its films in the system's
# libavcodec, any version from 58 to 63. Sets $codec when one of them loads,
# $music when one can play the music, and $half to what one that does not load
# needs. $film_decoder is 1 when one can play the films. It is "unasked" when
# only 58.134 can: one system names 58's file by its second number too, and the
# game looks there for the music's decoder alone.
# Some systems build libavcodec without one of the decoders. The names of all
# codecs are in every build, so a name says nothing; these words are messages of
# the two decoders themselves. The game takes the first version that has what it
# needs
find_decoder()
{
	film_words='Too many block type values'
	music=
	half=
	codec=
	film_decoder=
	for number in 63 62 61 60 59 58 58.134
	do
		if opens libavcodec.so.$number
		then
			codec=1
			grep -a -q -F 'prev_block_len_bits %d out of range' "$root$place" && music=1
			if grep -a -q -F "$film_words" "$root$place"
			then
				[ $number = 58.134 ] && film_decoder=${film_decoder:-unasked} || film_decoder=1
			fi
		elif [ "$lacks" ]
		then
			half=$lacks
		fi
	done
}

# Adds the package with the 32-bit libavcodec to what is to be installed, or says
# that this check does not know the package. One name a system does not know stops
# the whole command, so a name goes into it only where it is known
want_decoder()
{
	package=
	case $family in
	debian)
		# The library's number depends on the release. The system's own list of
		# packages has it. Where that list names none, it goes by the release's
		# name: the numbers below are those of the releases' public lists
		number=$(apt-cache search --names-only '^libavcodec[0-9]+$' 2> /dev/null | sed -n 's/^libavcodec\(5[89]\|6[0-3]\) .*/\1/p' | sort -n | tail -n 1)
		[ "$number" ] || case " $release" in
		*" jammy "* | " ubuntu 22.04 "* | *" bullseye "* | " debian 11 "*) number=58 ;;
		*" bookworm "* | " debian 12 "*) number=59 ;;
		*" noble "* | " ubuntu 24.04 "*) number=60 ;;
		*" trixie "* | " debian 13 "*) number=61 ;;
		" ubuntu 26.04 "* | " ubuntu 26.10 "*) number=62 ;;
		esac
		[ "$number" ] && package=libavcodec$number:i386
		;;
	fedora) case $release in "fedora "*) package=libavcodec-free.i686 ;; esac ;;
	suse)
		case $release in
		"opensuse-tumbleweed "*) package=libavcodec62-32bit ;;
		"opensuse-leap 15.6 "*) package=libavcodec58_134-32bit ;;
		esac
		;;
	arch) aur="$aur lib32-ffmpeg" ;;
	"") package="libavcodec, version 58 to 63" ;;
	esac
	if [ "$package" ]
	then
		want "$package" "$package" "$package" "" "$package"
	elif [ "$gone" ]
	then
		unmet=1
	elif [ "$family" != arch ]
	then
		to_know "This check does not know the decoder's package on this release: look for a 32-bit libavcodec in the system's list of packages."
	fi
}

# what to do about a libavcodec that was built without a decoder the game needs
full_decoder_advice="On Fedora install libavcodec-freeworld.i686 from RPM Fusion, elsewhere your system's full libavcodec, the 32-bit one."

look_at_sound()
{
	part "The sound"
	if opens libpulse.so.0
	then
		passed "The sound library is here in its 32-bit form."
	else
		if opens libasound.so.2
		then
			passed "The sound card's library (ALSA) is here in its 32-bit form; the desktop's own is not, so the game may find the card taken by another program."
		else
			failed "No sound library is here in its 32-bit form: the game runs without a sound."
		fi
		want libpulse.so.0 libpulse0:i386 pulseaudio-libs.i686 lib32-libpulse libpulse0-32bit
	fi

	find_decoder
	if [ "$music" ]
	then
		passed "The music's decoder (libavcodec) is here in its 32-bit form."
	elif [ "$codec" ]
	then
		failed "The game's music will be silent: the 32-bit libavcodec here was built without the decoder for it. $full_decoder_advice"
	else
		if [ "$half" ]
		then
			failed "The game's music will be silent: its decoder, the 32-bit libavcodec, is here, but not what it needs in turn: $half. The game's films need it too."
		else
			failed "The game's music will be silent: its decoder, libavcodec, is not here in its 32-bit form (any version from 58 to 63 does). The game's films need it too."
		fi
		want_decoder
	fi
}

# Lists the gamepads the kernel knows, a line for each: its event device, a colon
# and one of these words, as in event5:left. Those that a program made are left
# out.
#   (nothing)    a gamepad with the usual buttons
#   own          the kernel gives its buttons plain numbers (from 288, 0x120) and
#                no A button (304, 0x130), so that only a line of a list of
#                gamepads says which is which. The first 24 digits of that line
#                follow the word
#   none         it has an A button and neither a stick nor a direction pad, as
#                some keyboards do. A direction pad has buttons (from 544, 0x220)
#                or axes (from 16)
#   left, right  one of the two halves of one of Nintendo's
#                (port/runtime/gamepad_evdev_halves.c)
# KEY and ABS are rows of bits in hexadecimal words, and the last word has the
# lowest numbers. digit gives the one hexadecimal digit that holds the bit of a
# number. 304 and 544 are the lowest bit of theirs, which is set in 1, 3, 5, 7,
# 9, b, d and f. In the first digit of ABS, 1, 3, 5 and 7 have the left stick
# (bit 0) and not the right one (bit 3), and 8, a, c and e the right one and not
# the left. The maker 7e05 is Nintendo's 057e, its low byte first
pad_list()
{
	awk -v bits="$(getconf LONG_BIT 2> /dev/null)" '
		BEGIN { bits = bits == 32 ? 32 : 64 }
		function digit(words, count, number,    word) {
			word = count - int(number / bits)
			return word < 1 ? "0" : substr("0000000000000000" words[word], length(words[word]) + 16 - int(number % bits / 4), 1)
		}
		function key(number) { return digit(keys, key_count, number) }
		function kind(    first, buttons, directions) {
			if (!key_count)
				return ""
			first = digit(axes, axis_count, 0)
			buttons = index("13579bdf", key(304))
			directions = index("13579bdf", key(544))
			if (maker == "7e05" && index("1357", first) && directions && !buttons)
				return "left"
			if (maker == "7e05" && index("8ace", first) && buttons && !directions)
				return "right"
			if (!buttons)
				return key(288) key(292) key(296) key(300) != "0000" ? "own" : ""
			return first digit(axes, axis_count, 16) key(544) == "000" ? "none" : ""
		}
		# a number of the device, its low byte first as in a line
		function number_of(name) {
			if (!match($0, name "=[0-9a-f]+"))
				return "0000"
			return substr($0, RSTART + RLENGTH - 2, 2) substr($0, RSTART + RLENGTH - 4, 2)
		}
		function tell() {
			if (event != "" && !made)
				print event ":" kind() (kind() == "own" ? digits : "")
			event = ""
			made = key_count = axis_count = 0
		}
		/^I:/ || /^$/ { tell() }
		/^I:/ {
			maker = number_of("Vendor")
			digits = number_of("Bus") "0000" maker "0000" number_of("Product") "0000"
		}
		/^S: Sysfs=\/devices\/virtual\/input\// { made = 1 }
		/^H: Handlers=.*js[0-9]/ && match($0, /event[0-9]+/) { event = substr($0, RSTART, RLENGTH) }
		/^B: KEY=/ { key_count = split(substr($0, 8), keys, " ") }
		/^B: ABS=/ { axis_count = split(substr($0, 8), axes, " ") }
		END { tell() }' "$root/proc/bus/input/devices"
}

# whether the window library's own list has a line that begins with these
# digits: the game takes it from there (port/runtime/gamepad_evdev_maps.c). On
# newer systems SDL 3 has the list
has_line()
{
	for library in libSDL2-2.0.so.0 libSDL3.so.0
	do
		place=$(find_32 $library)
		[ "$place" ] && grep -a -q "$1[0-9a-f]\{4\}0000," "$root$place" && return
	done
	return 1
}

# Counts the gamepads of pad_list, without those of the word none. $pads is how
# many there are, $closed how many of them this account may not read, $own_way
# how many number their buttons in a way that no list here knows, and $shown how
# many more a program shows. $alone is how many halves lack their other half, and
# $playable how many gamepads are left when two halves count as one and a half
# alone does not count
count_gamepads()
{
	pads=0
	closed=0
	own_way=0
	none=0
	left=0
	right=0
	for pad in $(pad_list)
	do
		case $pad in
		*:none)
			none=$((none + 1))
			continue
			;;
		*:left) left=$((left + 1)) ;;
		*:right) right=$((right + 1)) ;;
		*:own*) has_line "${pad#*:own}" || own_way=$((own_way + 1)) ;;
		esac
		pads=$((pads + 1))
		[ -r "$root/dev/input/${pad%:*}" ] || closed=$((closed + 1))
	done
	shown=$(($(grep -c '^H: Handlers=.*js[0-9]' "$root/proc/bus/input/devices") - pads - none))
	# two halves play as one gamepad, and one alone does not
	pairs=$((left < right ? left : right))
	alone=$((left + right - 2 * pairs))
	playable=$((pads - pairs - alone))
}

look_at_gamepads()
{
	part "Gamepads"
	if [ -r "$root/proc/bus/input/devices" ]
	then
		count_gamepads
		if [ $closed -gt 0 ] && [ $shown -gt 0 ]
		then
			to_know "$closed of $pads gamepads may not be read by your account, and a program shows $shown. Such a program can close a gamepad to put its own in its place, and then the game takes that one. If yours does nothing in the game, install the package with the rules for gamepads (steam-devices on most systems) and plug the gamepad in again."
		elif [ $closed -gt 0 ]
		then
			failed "$closed of $pads gamepads may not be read by your account. The package with the rules for gamepads mends that (steam-devices on most systems); plug the gamepad in again after it."
		elif [ $own_way -gt 0 ]
		then
			to_know "Gamepads that number their buttons in a way of their own: $own_way of $pads. The game can use such a one only with a line for it in settings.txt, HALO2_PORT_GAMEPAD_MAP. If you have given it none, play once: the game's log says which line it needs."
		elif [ $playable -gt 0 ]
		then
			passed "Gamepads that can be read: $playable."
		elif [ $alone -gt 0 ]
		then
			: # (said below)
		elif [ $shown -gt 0 ]
		then
			passed "Gamepads that a program shows: $shown."
		else
			to_know "No gamepad is plugged in. The keyboard and the mouse play the game too."
		fi
		if [ $alone -gt 0 ]
		then
			to_know "Halves of a gamepad without their other half: $alone. The left and the right half play as one gamepad, so connect both."
		fi
		if [ $playable -gt $closed ] && [ $shown -gt 0 ]
		then
			to_know "A program shows $shown more, as Steam can do with a pad it looks after. The game leaves the copies out; another player's pad plays from its first button on."
		fi
	else
		not_checked "The system does not say which gamepads are plugged in."
	fi
}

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

# Finds the folder of the game's saves ($folder) and the player's copy of the
# game ($data). $nearest is the first folder that is there, from $folder upward.
# With a folder named drives beside this file it also sets HALO2_PORT_ROOT for
# the program, unless the player has set it.
find_saves()
{
	# the runtime's own rule (port/runtime/paths.c, port_root_folder): in the
	# user's home, or beside the program for a user with none
	home=${HOME:-$(getent passwd "$(id -u)" 2> /dev/null | cut -d : -f 6)}
	[ "$home" ] || home=$(dirname "$(readlink -f "${program:-$0}")")
	case ${XDG_DATA_HOME:-} in
	/*) shares=$XDG_DATA_HOME ;;
	*) shares=$home/.local/share ;;
	esac
	# With a folder named drives beside this file and play.sh they are in that one: two
	# copies of the game that run at once on one PC need one each
	drives=$shares/halo2-port
	[ -d "$own/drives" ] && drives=$own/drives

	find_settings
	folder=$(setting_path HALO2_PORT_ROOT)
	[ "$folder" ] || folder=$drives
	# (the program is started below as play.sh would: with the same folder)
	if [ -d "$own/drives" ] && [ -z "${HALO2_PORT_ROOT:-}" ]
	then
		HALO2_PORT_ROOT=$drives
		HALO2_PORT_FILE_FIRST="${HALO2_PORT_FILE_FIRST:+$HALO2_PORT_FILE_FIRST }HALO2_PORT_ROOT"
		export HALO2_PORT_ROOT HALO2_PORT_FILE_FIRST
	fi
	# the player's copy of the game: as a setting names it, the files of a disc
	# image that were all copied beside this file, or as the program wrote it down
	[ "$data" ] || data=$(setting_path HALO2_PORT_DRIVE_D)
	[ -z "$data" ] && ls "$own/game files" 2> /dev/null | grep -qi '^maps$' && [ ! -e "$own/game files/copy-begun.txt" ] &&
		data="$own/game files"
	[ -z "$data" ] && [ -r "$folder/data-folder.txt" ] && data=$(sed -n 1p "$folder/data-folder.txt")
	nearest=$folder
	while [ ! -d "$nearest" ] && [ "$nearest" != / ] && [ "$nearest" != . ]
	do
		nearest=$(dirname "$nearest")
	done
}

# The room, in MB, that the game's copies of its maps want, 1500 at the most and
# 200 to spare, and the room for the files of a disc's image when the player has
# them copied. windows/pc_check_pc.c has the same numbers
copies_mb=1700
image_mb=5000

look_at_saves()
{
	part "The folder for saves and settings"
	if [ -w "$nearest" ]
	then
		passed "The folder can be written to."
	else
		failed "The folder cannot be written to: the game can keep no profile and no saved game. Give your account the right to write there, or name another folder with HALO2_PORT_ROOT."
	fi
	room=$(df -Pk "$nearest" 2> /dev/null | awk 'NR == 2 { print int($4 / 1024) }')
	if [ -z "$room" ]
	then
		not_checked "The system does not say how much room the folder's disk has."
	elif [ "$room" -lt $copies_mb ]
	then
		# the copies that earlier games left there have their room already (and the
		# disc's files in d, where an image was given, are no copies of that kind)
		kept=$(du -skc "$folder"/[zn]/cache*.map 2> /dev/null | awk 'END { print int($1 / 1024) }')
		if [ $((room + ${kept:-0})) -lt $copies_mb ]
		then
			failed "The folder's disk has $room MB free. The game keeps copies of its maps there, up to 1500 MB, and says that the disc is dirty or damaged when the disk is full. Make room first."
		else
			passed "The folder's disk has $room MB free beside the copies of the maps that are there."
		fi
	else
		passed "The folder's disk has room for the game's copies of its maps ($room MB free)."
		[ -z "$data" ] && [ "$room" -lt $((copies_mb + image_mb)) ] &&
			to_know "If you want the files of your disc's image copied, that takes about 5 GB more, there or beside the game. The game can also play from the image where it lies, or from a folder with the disc's files."
	fi
	for name in log.txt log-before.txt
	do
		[ -r "$folder/$name" ] || continue
		fault=$(sed -n 's/^port runtime: the game crashed: \([a-z ]* (signal [0-9]*)\).*/\1/p' "$folder/$name" | head -n 1)
		when="The last game"
		[ $name = log-before.txt ] && when="The game before the last"
		[ "$fault" ] && to_know "$when started with no terminal ended in a crash: $fault. Its lines are in $name, in the folder for saves."
	done
}

# Whether the log of the last game ($log) has a line that fits the pattern $1.
# With it the functions from here to look_at_last_game say how that game went,
# the same as check-pc.exe (port/runtime/windows/pc_check_game.c). The log's
# lines may name folders, so only their kinds are told
told() { grep -a -q "$1" "$log"; }

# whether it ended with its pictures stopped, and not by a crash (the log has a
# line for each time they stop, and one when they come again)
stood_still()
{
	! told "^port runtime: the game crashed: " &&
		[ "$(grep -a -c '^port link: no new picture for ' "$log")" -gt "$(grep -a -c '^port link: a new picture again, after ' "$log")" ]
}

# whether its window opened, what drew it and how fast
tell_last_picture()
{
	if told " frames shown (" || told "^port window: [0-9]* x [0-9]* ("
	then
		passed "The last game opened its window."
		# (each end of the game's own leaves one of these lines; a game that
		# runs now has the log locked)
		told " moves made unaligned in the run" || told "^port runtime: the game crashed: " || told "the program's end did not finish" ||
			stood_still || ! flock -n "$log" true 2> /dev/null ||
			to_know "The last game was gone all at once, without a word of its own. The system ends a program like that when the PC has no memory left: close other programs, a web browser first. (It looks the same when somebody ended it in a list of programs, or when the PC lost its power.)"
	elif told "the game's window could not be opened"
	then
		failed "The last game could open no window. Look above, under \"The window\"."
	else
		failed "The last game ended before its window opened. Look in log.txt in the folder for saves."
	fi
	stood_still &&
		failed "The last game showed no new picture for 10 seconds or more, and none came until it ended. When you ask for help, send report.txt, which make-report.sh makes: it says where the game was."
	if told "graphics: Vulkan backend off" || told "graphics: Vulkan backend on (llvmpipe"
	then
		failed "The processor drew the last game, many times slower than a graphics card. Look above, under \"The graphics card\". If nothing is missing there, the card may be too old for Vulkan, or this PC has none."
	elif told "graphics: Vulkan backend on"
	then
		passed "The last game was drawn through the graphics card's driver."
	fi
	rates=$(grep -a -o ' frames shown ([0-9]*' "$log" | sed 's/.*(//' | sort -n |
		awk '{ rate[NR] = $1 } END { if (NR >= 5) print rate[int((NR + 1) / 2)], rate[1] }')
	[ "$rates" ] &&
		to_know "The last game showed ${rates% *} pictures a second as a rule and ${rates#* } at the slowest (the menus and the loading count too)."
}

tell_last_disk()
{
	told "port runtime: drives: .* is full: the " &&
		failed "The disk ran full in the last game. The game's own words for that are a dirty or damaged disc, or a profile that cannot be saved. Make room, 1500 MB and more, on the disk of the folder for saves."
	told "port runtime: drives: the game may not write in " &&
		failed "The last game could not write in the folder it keeps its saves and its copies of the maps in. Give your account the right to write there."
	{ told " is no longer there: its drive was unplugged" || told "The drive was unplugged, its network is down, or it is failing"; } &&
		failed "In the last game a disk went away or failed: its stick was pulled out, or its network was down. Copy the game's files to a disk inside the PC."
}

tell_last_sound()
{
	lost=$(grep -a -c "output: no sound device now" "$log")
	back=$(grep -a -c "output: a sound device opened" "$log")
	if told ", using silence" || told "silence, as no way to the speakers opened"
	then
		failed "The last game had no sound: no way to the speakers opened. Look above, under \"The sound\". If nothing is missing there, restart the PC and start the game again."
	elif [ "$lost" -gt "$back" ]
	then
		failed "The last game had no sound device at its end (without one, or without the desktop's sound server: $lost; found again: $back). See whether another program is heard now. If none is, plug in or switch on speakers or headphones, or restart the PC."
	elif [ "$lost" -gt 0 ]
	then
		to_know "The last game was without a sound device for a while ($lost) and found one again each time."
	fi
	told "music is silent" &&
		failed "The last game had no music. Look above, under \"The sound\". If nothing is missing there, the libavcodec here does not take the game's music: install your system's newest one, in its 32-bit form."
}

tell_last_settings()
{
	keys=$(grep -a -c '^port window: map: "' "$log")
	[ "$keys" = 0 ] ||
		to_know "Your own keys, HALO2_PORT_WINDOW_MAP in settings.txt, have something that the last game could not use (parts of the line: $keys). log.txt in the folder for saves names it and what would be right: look there for \"is left out\"."
	told "^port window: map: the file " &&
		to_know "The last game could use nothing of your file of keys, HALO2_PORT_WINDOW_MAP_FILE in settings.txt. See whether it is there under just that name."
}

look_at_last_game()
{
	log=$folder/log.txt
	[ -r "$log" ] && told "^port runtime: this game's settings: " || return
	part "The last game"
	tell_last_picture
	tell_last_disk
	tell_last_sound
	tell_last_settings
	told "^port online: another program on this PC has the ports " &&
		to_know "The last game took other network ports than the usual ones, which another program or a second copy of the game had. That is no fault."
	told " was built from another state of the port: " &&
		to_know "The last game met a copy of the game on your network that is of another build of the port: the two cannot play together. Everybody needs a folder of the same build."
}

# the map packs, by the program's look at them ($program_output): how many there
# are, and what is wrong with one. The other lines on them are for the log
tell_packs()
{
	while IFS= read -r pack_line
	do
		case $pack_line in
		'' | "pack "*) ;;
		"fault: "*)
			pack_line=${pack_line#fault: }
			failed "Map packs: ${pack_line%% The folder: *}"
			said="$said${said:+$newline}Map packs: $pack_line"
			;;
		*) to_know "Map packs: $pack_line" ;;
		esac
	done << END
$(printf '%s\n' "$program_output" | sed -n 's/^port runtime: map packs: //p')
END
}

# what the program said in its look ($program_output, $status): of the settings
# file, the player's copy and the map packs
tell_look()
{
	look_told=1
	passed "The game's program starts here."
	# (the lines of the settings file it has no use for, as it says them; they may name folders)
	unusable=$(printf '%s\n' "$program_output" | awk '/^port runtime: settings: .*, line [0-9]+: / { n++ }
		/^port runtime: settings: [0-9]+ more lines / { n += $4 } END { print n + 0 }')
	[ "$unusable" = 0 ] ||
		to_know "The settings file, settings.txt, has lines that the game cannot use ($unusable of them): its own values count there. The game's log, log.txt, says of each what is wrong with it."
	printf '%s\n' "$program_output" | grep -a -q "the game reads this file, and not the settings.txt beside its program" &&
		to_know "There is a settings.txt beside the game's program, and the game does not read it. It reads the one in the folder for saves: put your lines into that one."
	if [ -z "$data" ]
	then
		:
	elif [ $status = 0 ] && [ -f "$data" ]
	then
		passed "The image of your disc is in order, and the game can play from it."
	elif [ $status = 0 ]
	then
		passed "The folder of your copy of the game's files is in order."
	else
		# Give the player the details, which can name folders,
		# apart from the fault the check below already explains.
		said=$(printf '%s\n' "$program_output" | sed -n 's/^port link: game data: //p' | grep -v "^the game's executable, default.xbe, ")
		if [ "$said" ] || ! printf '%s\n' "$program_output" | grep -q '^port link: game data: '
		then
			failed "Something is wrong with the folder of your copy of the game's files. Start the game: it says at once which file it is and what to do. Mostly the copy stopped half way: copy the whole maps folder again."
		fi
	fi
	tell_packs
}

# Starts the game's program for its look at the player's copy, which ends before
# the game begins, and tells how that went. Leaves the program's lines in
# $program_output and its status in $status: 0 when the copy is in order, 1 when
# something is wrong with it, 2 when the program cannot have its memory, 6 when
# the image of the disc is of no use, and its line says why. With any other it did
# not start.
# For the file to send, the program says the settings that are not its own too.
# With no folder named the program becomes play.sh, which asks the
# player for one: so it gets one, though no copy of the game is there.
# An image is looked at where it lies, whatever the player wants of it for
# the game
start_program()
{
	look=1
	[ "$whole" ] && look=settings
	program_output=$(HALO2_PORT_DATA_CHECK=$look HALO2_PORT_COPY_IMAGE=0 HALO2_PORT_DRIVE_D="${data:-$folder}" timeout 60 "$program" 2>&1 < /dev/null)
	status=$?
	# (a program that starts says its settings first of all, also one that ends soon after)
	printf '%s\n' "$program_output" | grep -q '^port runtime: settings: [A-Z0-9_]* = ' && look_told=1
	case $status in
	0 | 1) tell_look ;;
	6)
		passed "The game's program starts here."
		said=$(printf '%s\n' "$program_output" | sed -n 's/^port link: //p' | grep -v '^disc image: ')
		failed "The game cannot play from the file that was given as your copy of the game: it is no image of the disc, or not a whole one. Start the game: it says at once what is wrong, and asks for another one."
		;;
	2) failed "The game's program starts and cannot have the memory it needs at its fixed places. A program that adds itself to every other one takes them (an overlay, LD_PRELOAD): start the game without it." ;;
	*)
		lacks=$(printf '%s\n' "$program_output" | sed -n 's/.*error while loading shared libraries: \([A-Za-z0-9_.+-]*\):.*/\1/p' | head -n 1)
		failed "The game's program does not start here (status $status${lacks:+: the library $lacks is not here in its 32-bit form}). Unpack the whole folder again and start it there. If it comes again, start make-report.sh and send report.txt when you ask for help."
		;;
	esac
}

look_at_program()
{
	[ "$program" ] || return
	part "The game's program"
	if [ "$start_build" ] && [ "$build" != "$start_build" ]
	then
		failed "The game's program is not the one of $start_build, which play.sh here belongs to${build:+: it is of $build}. One of the two stayed from another version. Unpack the whole file you downloaded into a new folder and start play.sh there."
	elif [ "$build" ]
	then
		passed "This is $build${start_build:+: the program and play.sh are of one build}."
	fi
	if [ ! -r "$program" ]
	then
		failed "The game's program could not be opened. Unpack the whole folder again and start it there."
	# (ls shows the mark of a program, the owner's x. Where the file has it and the
	# system still says that it cannot be started, the disk runs no programs)
	elif [ ! -x "$program" ] && case $(ls -ld "$program") in -??x*) ;; *) false ;; esac
	then
		failed "This folder is on a disk that runs no programs (a USB stick, a disk shared with Windows or a system folder is often set up so). Move the whole folder into your home folder and start it there."
	elif [ ! -x "$program" ]
	then
		failed "The game's program is not marked as one: some ways of unpacking lose the mark. In the file manager: its properties, \"executable as a program\"; in a terminal: chmod +x and its name."
	elif [ -z "$runs" ]
	then
		failed "The game's program does not start here: no 32-bit program does. What to do is said above, where the system is looked at."
	else
		start_program
	fi
}

# Sets $maps, $executable and $films to what the player's copy ($data) has. What it
# lacks stays empty. A folder is looked through here. An image is judged by what the
# program said of it: one of no use has the status 6, and any other can lack the
# films alone
find_copy()
{
	maps=
	executable=
	films=
	if [ -f "$data" ]
	then
		[ "${status:-}" = 6 ] && return
		maps=$data
		executable=$data
		case ${program_output:-} in *"the image of your disc has no films"*) ;; *) films=1 ;; esac
		return
	fi
	for name in "$data"/[Mm][Aa][Pp][Ss] "$data"/[Dd][Ee][Ff][Aa][Uu][Ll][Tt].[Xx][Bb][Ee] "$data"/[Bb][Ii][Nn][Kk]/*.[Bb][Ii][Kk]
	do
		[ -d "$name" ] && maps=$name
		case $name in *.[Bb][Ii][Kk]) [ -f "$name" ] && films=1 && continue ;; esac
		[ -f "$name" ] && executable=$name
	done
}

# Tells whether the game's executable lies beside the maps folder and is one that
# the program can use. The port reads the first level's own data in it, so without
# it the menus work and a level does not begin. Nothing is told when a setting
# names the executable (HALO2_PORT_XBE), or when there is no maps folder: that
# folder is the wrong one, and the program has said so
look_at_executable()
{
	if [ "$data" ] && [ "$maps" ] && [ -z "$(setting_path HALO2_PORT_XBE)" ]
	then
		if [ "$executable" ]
		then
			# (what the program has against it: the file may be cut short or another program's)
			case ${program_output:-} in
			*"game data: the game's executable, default.xbe, is not one this program can read"*)
				failed "Your copy of the game's executable (default.xbe) is not one that the game can use: it must be the console game's own, whole and unchanged. The menus work without it, and the game stops as a level or a match begins. Copy it again from your own copy of the game." ;;
			*"game data: the game's executable, default.xbe, cannot be opened"*)
				failed "Your copy of the game's executable (default.xbe) may not be opened by your account. The menus work without it, and the game stops as a level or a match begins. Give your account the right to read it, or copy it again." ;;
			*) passed "Your copy of the game's executable is beside the maps folder, for the first level." ;;
			esac
		else
			failed "Your copy of the game's executable (default.xbe) is not beside the maps folder. The menus work without it, and the game stops as a level or a match begins: copy it there. The game's files must be the console's, not another edition's."
		fi
	fi
}

look_at_films()
{
	[ "$data" ] && [ "$maps" ] || return
	# (the game takes a decoder that lies beside its program first)
	for number in 63 62 61 60 59 58
	do
		near=$(dirname "$program")/libavcodec.so.$number
		is_32 "$near" && grep -a -q -F "$film_words" "$near" && film_decoder=1
	done
	if [ -z "$films" ]
	then
		to_know "Your copy has no films (the disc's folder bink, beside the maps folder): the game passes them over."
	elif [ "$film_decoder" = 1 ]
	then
		passed "Your copy has the game's films, and their decoder is here in its 32-bit form."
	elif [ "$film_decoder" ]
	then
		to_know "Your copy has the game's films, and the game finds this system's libavcodec for its music alone: it passes the films over."
	elif [ "$codec" ]
	then
		to_know "Your copy has the game's films, and the 32-bit libavcodec here was built without the decoder for them: the game passes them over. $full_decoder_advice"
	fi
}

say_what_to_do()
{
	put ""
	if [ $failures = 0 ]
	then
		put "All passed."
	else
		put "What did not pass: $failures."
	fi
	if [ "$packages" ]
	then
		put ""
		case $family in
		debian)
			put "What is missing, in a terminal:"
			put "    sudo dpkg --add-architecture i386"
			put "    sudo apt update"
			put "    sudo apt install $packages"
			;;
		fedora)
			if [ -e "$root/run/ostree-booted" ]
			then
				put "What is missing, in a terminal. Restart the PC after it:"
				put "    sudo rpm-ostree install $packages"
			else
				put "What is missing, in a terminal (a library's file name alone names its 32-bit package):"
				put "    sudo dnf install $packages"
			fi
			;;
		arch)
			put "What is missing, in a terminal, once the multilib part of /etc/pacman.conf is on:"
			put "    sudo pacman -Syu $packages"
			;;
		suse)
			put "What is missing, in a terminal:"
			put "    sudo zypper install $packages"
			;;
		*)
			put "What is missing: the 32-bit (i386 or i686) packages of your system for"
			put "    $packages"
			;;
		esac
	fi
	if [ "$aur" ]
	then
		put ""
		put "Missing too, and not in pacman's lists: these are in the AUR, the packages of Arch's users"
		put "(https://aur.archlinux.org), which a helper such as yay or paru installs:"
		put "   $aur"
	fi
	# a system whose own part nobody writes to, as on a handheld (Fedora's kind has
	# its own command, above)
	if [ "$packages$aur" ] && [ ! -e "$root/run/ostree-booted" ] &&
		grep -q '^[^ ]* / [^ ]* ro[, ]' "$root/proc/mounts" 2> /dev/null
	then
		put ""
		put "This system keeps its own part read-only, so it may refuse that, and its next update may take"
		put "the packages away again. Its own guide says how it takes packages."
	fi
	if [ "$unmet" ]
	then
		put ""
		put "This release of the system has given up most libraries for 32-bit programs, and no package of"
		put "its own brings what is missing here. Current releases of Debian, Ubuntu, Fedora, openSUSE"
		put "Tumbleweed and Arch have them."
	fi
}

# ---- the file to send ----

# names of users and PCs that are left as they are: words of the port's own
# lines, and names that many PCs have (windows/report.h has the same)
plain_words="port runtime link game games gamer halo player user users admin administrator owner guest test tester \
home root default public local localhost pc computer desktop laptop steam deck steamdeck linux ubuntu debian \
fedora arch windows wine program window sound music picture graphics online name report saves copy folder address \
this the and of for file files log line lines settings on in is it no not workgroup"

# the names to take out, a line each: what it is, the words in its place, the
# name. F a folder, H one below which every folder is the player's, N a name,
# P a person's, of which each word is a name too
names=
name_row()
{
	[ "$3" ] && names="$names$1	$2	$3
"
}

folder_row()
{
	# A leading // may be a share, even if readlink would make it a single /.
	case $3 in /[!/]*) ;; *) return ;; esac
	name_row "$1" "$2" "$3"
	name_row "$1" "$2" "$(readlink -f "$3" 2> /dev/null)"
}

learn_names()
{
	account=$(getent passwd "$(id -u)" 2> /dev/null)
	folder_row F "(the port's folder)" "$own"
	[ "$program" ] && folder_row F "(the port's folder)" "$(dirname "$program")"
	folder_row F "(your copy of the game)" "$data"
	folder_row F "(your copy of the game)" \
		"$(sed -n 's/^port runtime: your copy of the game: //p' "$folder/log.txt" 2> /dev/null | head -n 1 | tr -d '\r')"
	folder_row F "(saves)" "$folder"
	for user_home in "$home" "${HOME:-}" "$(printf '%s\n' "$account" | cut -d : -f 6)"
	do
		folder_row H "(home)" "$user_home"
		name_row N "(user)" "$(basename "/$user_home")"
	done
	for user_name in "$(id -un 2> /dev/null)" "${USER:-}" "${LOGNAME:-}"
	do
		name_row N "(user)" "$user_name"
	done
	# the person's name, and what else the list of users has with it
	name_row P "(user)" "$(printf '%s\n' "$account" | cut -d : -f 5)"
	for pc_name in "$(uname -n 2> /dev/null)" "${HOSTNAME:-}" "$(cat "$root/etc/hostname" 2> /dev/null)"
	do
		name_row N "(this PC)" "$pc_name"
		name_row N "(this PC)" "${pc_name%%.*}"
	done
	# each name in small letters and in capitals: awk changes only those of the
	# plain alphabet, so it would not know a name with an accent again
	[ "$(printf x | sed 's/x/\U&/')" = X ] || return
	names="$names$(printf '%s' "$names" | LC_ALL=C.UTF-8 sed -n \
		'/^[NP]/{h;s/\([^	]*	[^	]*	\)\(.*\)/\1\L\2/p;g;s/\([^	]*	[^	]*	\)\(.*\)/\1\U\2/p;}')
"
}

# Copies its input to its output without what says who the player is: the names in
# $names, other folders, addresses, serial numbers, and what the maps, films and
# fonts are called. Words in brackets stand in their place. report_cases.py lists
# what may be in no line. Start at the main rule, the last one before END. The
# functions above it are those of windows/report_lines.h, in the same order
names_out()
{
	tr -d '\000-\010\013-\037' | PORT_REPORT_NAMES=$names PORT_REPORT_PLAIN=$plain_words awk '
		# whether C is a letter or a digit of ASCII, or any byte outside ASCII, as
		# each byte of a letter with an accent is
		function letter(c) { return c != "" && (index(alnum, c) > 0 || index(ascii, c) == 0) }
		# Whether C is a letter or a digit of ASCII. Only such a one beside a number,
		# an address or a folder makes that a part of some other word: a text in
		# Japanese or Chinese has no spaces around them.
		function plain_letter(c) { return c != "" && index(alnum, c) > 0 }
		# Adds a name to the lists, the longest first, so that a folder is found
		# before the one it lies in. KIND and WORD are the first two parts of a
		# row of $names. ANYWHERE: a name of five letters or more counts in the
		# middle of a word too.
		function add_name(kind, word, text,    i, at) {
			sub(/\/+$/, "", text)
			gsub(/^[ \t]+|[ \t]+$/, "", text)
			text = tolower(text)
			if (kind == "H") {
				home[text] = 1
				kind = "F"
			}
			if (text == "" || ((kind text) in known))
				return
			if (kind == "N" && (length(text) < 2 || (text in plain)))
				return
			known[kind text] = 1
			for (at = count; at > 0 && length(name[at]) < length(text); at--) {
				name[at + 1] = name[at]; kinds[at + 1] = kinds[at]; put_in[at + 1] = put_in[at]; anywhere[at + 1] = anywhere[at]
			}
			at++
			count++
			name[at] = text
			kinds[at] = kind
			put_in[at] = word
			gsub(/[^\001-\177]/, "z", text) # (a letter of two bytes counts once)
			i = gsub(/zz/, "z", text)
			anywhere[at] = length(text) >= 5
		}
		# WORD and a number in brackets, as in (address 1). The same TEXT gets the
		# same number each time.
		function counted(word, text) {
			if (!((word text) in numbers))
				numbers[word text] = ++last[word]
			return "(" word " " numbers[word text] ")"
		}
		# LINE with WORDS in place of what stands between FROM and TO, or LINE as
		# it is where one of the two is not there. The words "film file" and
		# "map file" get a number too (counted), and the four letters of the
		# ending, .bik or .map, go with the name. LINE also stays as it is where
		# the text is default or begins with "(its name ", and where a map file is
		# one of needed or has a slash or an opening bracket in its name.
		function hide(line, from, to, words,    start, end, text) {
			if (!(start = index(line, from)))
				return line
			start += length(from)
			if (!(end = index(substr(line, start), to)))
				return line
			text = substr(line, start, end - 1)
			if (words == "film file") {
				words = counted(words, tolower(text))
				end += 4
			} else if (words == "map file") {
				sub(/\.[Mm][Aa][Pp]$/, "", text)
				if (text ~ /[\/\\(]/ || (tolower(text) in needed))
					return line
				words = counted(words, tolower(text))
				if (to == ".map ")
					end += 4
			} else if (text == "default" || text ~ /^\(its name /)
				return line
			return substr(line, 1, start - 1) words substr(line, start + end - 1)
		}
		# The length of a number that only one disk, device or account has, where
		# REST begins with one; 0 for none. Words may stand in front of the number,
		# such as "serial number: " or "usb-". KEEP is their length: they stay, and
		# the length that is returned does not count them. Groups with a - between
		# them are such a number in three forms: 8-4-4-4-12, the 4-4 of a disk, and
		# four or more fives, as a product has.
		function own_number(rest,    low, t, part, n, i, sizes) {
			keep = 0
			low = tolower(rest)
			if (low ~ /^(serial|s\/n|sn)/) {
				if (match(low, /^(serial|s\/n|sn)([ _-]?(number|no\.?|nr\.?))?["\047]?[ \t]*([:=#]+|is )[ \t]*["\047(]?/) ||
					match(low, /^((serial|s\/n|sn)[ _-]?(number|no\.?|nr\.?)|s\/n|sn)["\047]?[ \t]+["\047(]?/)) {
					keep = RLENGTH
					if (match(substr(rest, keep + 1), /^[^ \t,;"\047()]+/) && substr(rest, keep + 1, RLENGTH) ~ /[0-9]/)
						return RLENGTH
				}
			}
			if (match(low, /^vid_[0-9a-f]+&pid_[0-9a-f]+/) || match(low, /^usb-/) || (low !~ /^by-hand\.txt/ && match(low, /^by-/))) {
				keep = RLENGTH
				if (match(substr(rest, keep + 1), /^[^ \t,;"\047()]+/))
					return RLENGTH
			}
			keep = 0
			if (match(low, /^s-1-[0-9]+(-[0-9]+)+/))
				return RLENGTH
			if (match(rest, /^[0-9A-Za-z]+(-[0-9A-Za-z]+)+/)) {
				t = substr(rest, 1, RLENGTH)
				n = split(t, part, "-")
				for (i = 1; i <= n; i++)
					sizes = sizes length(part[i]) " "
				if ((sizes == "8 4 4 4 12 " || sizes == "4 4 ") && t !~ /[^0-9A-Fa-f-]/)
					return length(t)
				if (sizes ~ /^5 5 5 (5 )+$/)
					return length(t)
			}
			# ten or more capital letters and digits, and not the name of a color
			# format such as R16G16B16A16
			if (match(rest, /^[0-9A-Z]+/) && RLENGTH >= 10 && !plain_letter(substr(rest, RLENGTH + 1, 1))) {
				t = substr(rest, 1, RLENGTH)
				if (t ~ /[G-Z]/ && t ~ /[0-9].*[0-9].*[0-9]/ && t !~ /^([A-Z][0-9]+)+$/)
					return RLENGTH
			}
			return 0
		}
		# the length of an address that begins REST, 0 for none, or less than 0
		# for a row of bytes
		# (For each byte outside ASCII, REST has a z, which counts as a letter, and
		# HARD has the byte 127, which does not)
		function address(rest, hard,    t, copy, marks, twice, size, part, i) {
			if (match(rest, /^[A-Za-z][0-9A-Za-z+.-]*:\/\/[^ \t"\047<>]+/)) {
				t = substr(rest, 1, RLENGTH)
				sub(/[.,;:)]+$/, "", t)
				return length(t)
			}
			if (match(rest, /^[0-9A-Za-z._%+-]+@[0-9A-Za-z.-]+/)) {
				t = substr(rest, 1, RLENGTH)
				if (substr(t, index(t, "@") + 1) ~ /[0-9A-Za-z-]\.[A-Za-z][0-9A-Za-z]/) {
					sub(/[.-]+$/, "", t)
					return length(t)
				}
			}
			rest = hard
			if (match(rest, /^[0-9A-Fa-f]+/) && RLENGTH >= 12 && !plain_letter(substr(rest, RLENGTH + 1, 1)))
				return -RLENGTH
			if (match(rest, /^0[xX][0-9A-Fa-f]+/) && RLENGTH >= 14 && !plain_letter(substr(rest, RLENGTH + 1, 1)))
				return -RLENGTH
			# (bytes one by one: six or more, or four with 0x)
			if (match(rest, /^[0-9A-Fa-f][0-9A-Fa-f]( [0-9A-Fa-f][0-9A-Fa-f])+/)) {
				size = RLENGTH
				if (plain_letter(substr(rest, size + 1, 1)))
					size -= 3
				if (size >= 17)
					return -size
			}
			if (match(rest, /^0[xX][0-9A-Fa-f][0-9A-Fa-f](,? 0[xX][0-9A-Fa-f][0-9A-Fa-f])+/)) {
				size = RLENGTH
				if (plain_letter(substr(rest, size + 1, 1)))
					size -= substr(rest, size - 5, 1) == "," ? 6 : 5
				if (size >= 19)
					return -size
			}
			if (match(tolower(rest), network) && substr(rest, RLENGTH + 1) !~ /^([0-9A-Za-z_-]|\.[0-9A-Za-z-])/)
				return RLENGTH
			if (match(rest, /^[0-9A-Fa-f:]+/) && !plain_letter(substr(rest, RLENGTH + 1, 1))) {
				t = substr(rest, 1, RLENGTH)
				if (t ~ /[^:]:$/)
					t = substr(t, 1, length(t) - 1)
				copy = t
				marks = gsub(/:/, ":", copy)
				twice = index(t, "::")
				if (marks == 5 && t ~ /^[^:][^:]:[^:][^:]:[^:][^:]:[^:][^:]:[^:][^:]:[^:][^:]$/)
					return length(t)
				if (length(t) > 2 && (twice || marks == 7) && t !~ /[^:][^:][^:][^:][^:]/) {
					size = length(t)
					if (twice && match(substr(rest, size + 1), /^(\.[0-9]+)+/))
						size += RLENGTH
					return size
				}
			}
			if (rest ~ /^[0-9A-Fa-f][0-9A-Fa-f][_-][0-9A-Fa-f][0-9A-Fa-f][_-][0-9A-Fa-f][0-9A-Fa-f][_-][0-9A-Fa-f][0-9A-Fa-f][_-][0-9A-Fa-f][0-9A-Fa-f][_-][0-9A-Fa-f][0-9A-Fa-f]/ && !plain_letter(substr(rest, 18, 1)))
				return 17
			if (match(rest, /^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+/)) {
				size = RLENGTH
				split(substr(rest, 1, size), part, ".")
				for (i = 1; i <= 4; i++)
					if (length(part[i]) > 3 || part[i] + 0 > 255)
						return 0
				if (plain_letter(substr(rest, size + 1, 1)) || substr(rest, size + 1) ~ /^\.[0-9]/)
					return 0
				return size
			}
			return 0
		}
		# Whether a path can end where REST begins.
		# A dot can end a sentence or be part of a longer name. So can a
		# space, if the next words go on with a slash.
		function path_end(rest) {
			sub(/^\./, "", rest)
			if (rest !~ /^ /)
				return rest == "" || rest ~ /^[]\t,"\047:;)}>]/
			return !match(rest, /[]\t,"\047:;}>\/]/) || substr(rest, RSTART, 1) != "/" || substr(rest, RSTART - 1, 1) == " "
		}
		# Whether REST, which follows a known folder, may stay in the report.
		# Only the folders named by the port, then at most one plain file.
		# The file still goes through the rules for maps and names.
		function may_follow(rest,    i, file) {
			while (match(rest, /^(maps|bink|fonts|drives|d|n|t|u|z|cache|sgf|halo2-port)/)) {
				if (substr(rest, RLENGTH + 1, 1) != "/") {
					if (path_end(substr(rest, RLENGTH + 1)))
						return 1
					break
				}
				rest = substr(rest, RLENGTH + 2)
			}
			if (rest == "")
				return 1
			if (!match(rest, /^[a-z0-9_-][a-z0-9_ -]*\.[a-z0-9]+/))
				return 0
			file = substr(rest, 1, RLENGTH)
			for (i = 1; i <= active; i++)
				if (kinds[use[i]] == "N" && index(file, name[use[i]]))
					return 0
			return path_end(substr(rest, length(file) + 1))
		}
		# ---- the parts of the main rule. They work on the line that it reads, which it
		# has in several forms: line, low in small letters, paths as low with a / for
		# each \, and flat and strict with one byte of ASCII for each byte outside it,
		# z and the byte 127. size is its length. at is the place that is looked at, and
		# out what is to be printed of the line up to there.

		# TEXT without its letters of several bytes. A byte outside ASCII that is left
		# is not UTF-8.
		function without_utf8(text) {
			gsub(/[\302-\337][\200-\277]|[\340-\357][\200-\277][\200-\277]|[\360-\364][\200-\277][\200-\277][\200-\277]/, "", text)
			return text
		}
		# LINE without the names and texts that lines of the port quote (hide)
		function hide_quoted(line) {
			if (index(line, "port link: game data: ") == 1) {
				# (the names of files, and what is read out of them)
				line = hide(line, " game data: the font ", " is missing from ", nameless)
				line = hide(line, " game data: the font ", " in ", nameless)
				line = hide(line, " of another build of the game (", "): ", "left out")
				line = hide(line, " map files (", " and others)", "map file")
				line = hide(line, " game data: ", ".map ", "map file")
			}
			# (a film with the console folder: the rest of the line says how it ended)
			if (index(line, "film: ") == 1)
				line = hide(line, "film: ", ".bik: ", "film file")
			if (index(line, " map ")) {
				line = hide(line, " map for \"", "\" (", nameless)
				line = hide(line, " mouse map \"", "\" (", nameless)
			}
			return line
		}
		# Finds the rows of the lists of names that this line has: use[1] to use[active].
		function find_active_names(    i) {
			active = 0
			for (i = 1; i <= count; i++)
				if (index(paths, name[i]))
					use[++active] = i
		}
		# whether the line has no sign of a name, a folder, an address or a number of
		# one device
		function nothing_to_hide() {
			return !active && line !~ /[\/\\@\200-\377]|:[0-9A-Fa-f]*:|[0-9]\.[0-9]+\.[0-9]+\.[0-9]|[0-9A-Fa-f][0-9A-Fa-f][ _-](0x)?[0-9A-Fa-f][0-9A-Fa-f][, _-]|[0-9A-Za-z]-[0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]|[0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]|[0-9A-Z][0-9A-Z][0-9A-Z][0-9A-Z][0-9A-Z][0-9A-Z][0-9A-Z][0-9A-Z][0-9A-Z][0-9A-Z]/ &&
				low !~ ending && low !~ /serial|sn|&pid_|usb-|by-|s-1-|\.map/
		}
		# leaves the line out from AT on
		function leave_rest_out() {
			out = out left_out
			at = size + 1
		}
		# Each of the next three looks for something that begins at AT. If there is one, it
		# adds to OUT what stands in its place, moves AT past it and returns 1. They
		# use what the main rule has set for the place: its byte c; first and start,
		# whether a name and whether a number, an address or a folder can begin there;
		# and rest and hard, the line from there on as flat and strict have it, or
		# nothing where neither can begin.

		# a folder: a known one, one of the console, or one that is left out with the
		# rest of the line
		function clean_path_at(    i, hit, after, drive) {
			for (i = 1; i <= active && !hit; i++)
				if (kinds[use[i]] == "F" && substr(paths, at, length(name[use[i]])) == name[use[i]])
					hit = use[i]
			if (hit) {
				after = substr(paths, at + length(name[hit]))
				if (substr(after, 1, 1) != "/" && !path_end(after)) {
					leave_rest_out()
					return 1
				}
				out = out put_in[hit]
				at += length(name[hit])
				if (substr(after, 1, 1) == "/") {
					out = out substr(line, at++, 1)
					if (at <= size && (name[hit] in home || !may_follow(substr(after, 2))))
						leave_rest_out()
				}
				return 1
			}
			# A path of the console itself may be in a log on Linux too.
			drive = start && rest ~ /^[A-Za-z]:[\/\\]/
			if (drive) {
				after = substr(paths, at + 3)
				if (after ~ /^(windows|program files( \(x86\))?|programdata\/microsoft)\// ||
					(c ~ /[DdNnTtUuZz]/ && may_follow(after))) {
					out = out substr(line, at, 3)
					at += 3
					return 1
				}
			}
			if (drive || (start && (rest ~ /^[\/\\][\/\\]./ ||
				(rest ~ /^\/[^ \/,;]/ && rest !~ /^\/(usr|lib|lib32|lib64|etc|dev|proc|sys|bin|sbin)([^0-9A-Za-z_.-]|$)/) ||
				rest ~ /^[Ff][Ii][Ll][Ee]:\/\//))) {
				leave_rest_out()
				return 1
			}
			return 0
		}
		# the name of a map, a number of one device, or an address
		function clean_identifier_at(    found, text) {
			if (start && match(hard, /^[^ \t\/\\"\047():,]+\.[Mm][Aa][Pp]/) && !plain_letter(substr(hard, RLENGTH + 1, 1))) {
				found = RLENGTH
				text = substr(low, at, found - 4)
				out = out (text in needed ? substr(line, at, found) : counted("map file", text))
				at += found
				return 1
			}
			if (start && (found = own_number(hard)) != 0) {
				out = out substr(line, at, keep) counted("number", substr(low, at + keep, found))
				at += keep + found
				return 1
			}
			if (rest != "" && (found = address(rest, hard)) != 0) {
				if (found < 0) {
					found = -found
					out = out "(bytes left out)"
				} else
					out = out counted("address", substr(low, at, found))
				at += found
				return 1
			}
			return 0
		}
		# a name from the lists, or a word that may be one and is not UTF-8
		function clean_name_at(    i, which, hit, found, text) {
			for (i = 1; i <= active && !hit; i++) {
				which = use[i]
				if (kinds[which] != "N" || substr(low, at, length(name[which])) != name[which])
					continue
				if (anywhere[which] || (first && !letter(substr(line, at + length(name[which]), 1))))
					hit = which
			}
			if (hit) {
				out = out put_in[hit]
				at += length(name[hit])
				return 1
			}
			if (broken && first && match(rest, /^[0-9A-Za-z]+/) && (text = substr(line, at, RLENGTH)) ~ /[\200-\377]/) {
				found = RLENGTH
				if (without_utf8(text) ~ /[\200-\377]/) {
					out = out "(a word left out)"
					at += found
					return 1
				}
			}
			return 0
		}
		BEGIN {
			# The endings of the name of a computer in a home network. A lone .box
			# or .private may be a file, so these two need one more word in front.
			ending = "[.](local|lan|home|localdomain|internal|intranet|localnet|homenet|homelan|homegroup|router|" \
				"home[.]arpa|mshome[.]net|speedport[.]ip|[a-z0-9-]+[.](box|private))"
			network = "^[a-z0-9-]+([.][a-z0-9-]+)*" ending
			alnum = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
			for (i = 1; i < 128; i++)
				ascii = ascii sprintf("%c", i)
			n = split(ENVIRON["PORT_REPORT_PLAIN"], row, " ")
			for (i = 1; i <= n; i++)
				plain[row[i]] = 1
			n = split(ENVIRON["PORT_REPORT_NAMES"], row, "\n")
			for (i = 1; i <= n; i++) {
				if (split(row[i], cell, "\t") < 3)
					continue
				if (cell[1] != "P") {
					add_name(cell[1], cell[2], cell[3])
					continue
				}
				parts = split(cell[3], one, ",")
				for (j = 1; j <= parts; j++)
					add_name("N", cell[2], one[j])
				gsub(/[]\001-\057:-@[\\^_`{|}~]+/, " ", cell[3])
				parts = split(cell[3], one, " ")
				for (j = 1; j <= parts; j++)
					add_name("N", cell[2], one[j])
			}
			left_out = "(a folder: the rest of this line is left out)"
			nameless = "(its name is left out)"
			needed["mainmenu"] = needed["shared"] = needed["single_player_shared"] = 1
		}
		/^port link: stack 0x/ { skipped++; next }
		{
			line = hide_quoted($0)
			low = tolower(line)
			paths = low
			gsub(/\\/, "/", paths)
			find_active_names()
			if (nothing_to_hide()) {
				print line
				next
			}
			flat = line
			gsub(/[^\001-\177]/, "z", flat)
			strict = line
			gsub(/[^\001-\177]/, "\177", strict)
			# Whether the line has bytes that are not UTF-8. A name cannot be found
			# in them, so a word that has some may be one, and is left out.
			broken = without_utf8(line) ~ /[\200-\377]/
			size = length(line)
			out = ""
			for (at = 1; at <= size; ) {
				before = at > 1 ? substr(line, at - 1, 1) : ""
				c = substr(line, at, 1)
				first = !letter(before)
				start = !plain_letter(before) && c !~ /[\200-\277]/ # (not in the middle of a letter of several bytes)
				rest = start || c == ":" ? substr(flat, at) : ""
				hard = rest == "" ? "" : substr(strict, at)
				if (!clean_path_at() && !clean_identifier_at() && !clean_name_at()) {
					out = out c
					at++
				}
			}
			print out
		}
		END {
			if (skipped)
				print "(" skipped " lines with the stack\047s words are left out)"
		}'
}

# Prints the log $2 of the folder for saves under the heading $1, with how old it
# is. A log of up to 480 KB is printed whole. Of a longer one only the first 96 KB
# and the last 384 KB are printed, in whole lines, and how much is left out
log_part()
{
	print_line ""
	print_line "==== $1 ($2) ===="
	if [ ! -r "$folder/$2" ]
	then
		print_line "(there is none)"
		return
	fi
	size=$(wc -c < "$folder/$2")
	age=$((($(date +%s) - $(stat -c %Y "$folder/$2")) / 60))
	if [ $age -lt 0 ]
	then
		:
	elif [ $age -lt 120 ]
	then
		print_line "(written $age minutes before this report)"
	else
		print_line "(written $((age / 60)) hours before this report)"
	fi
	if [ "$size" -le $((480 * 1024)) ]
	then
		cat "$folder/$2"
		[ -z "$(tail -c 1 "$folder/$2")" ] || echo
	else
		head -c $((96 * 1024)) "$folder/$2" | sed '$d'
		print_line "($((size / 1024 - 480)) KB of this file are left out here)"
		tail -c $((384 * 1024)) "$folder/$2" | sed 1d
	fi
}
# one line of the file to send
print_line() { printf '%s\n' "$1"; }

# puts the player's own answer on whether an image's files are copied, if there
# is one. The game's program cannot say it: this file gives it another answer for
# its look (start_program)
put_image_setting()
{
	case ${HALO2_PORT_COPY_IMAGE:-} in
	0 | 1)
		print_line "HALO2_PORT_COPY_IMAGE = $HALO2_PORT_COPY_IMAGE (the environment)"
		return
		;;
	esac
	copies=$(in_file HALO2_PORT_COPY_IMAGE)
	case $copies in 0 | 1) print_line "HALO2_PORT_COPY_IMAGE = $copies (settings.txt)" ;; esac
}

# Prints the settings that are not the game's own: as its program says them, which
# it does first of all, or, when it did not start ($look_told is empty), the lines
# the player's file has. A text there may be a folder's name or an account's, so only
# numbers and a few known words are given
settings_part()
{
	if [ "$look_told" ]
	then
		printf '%s\n' "$program_output" | sed -n 's/^port runtime: settings: \([A-Z0-9_]* = .*\), from the \(.*\)$/\1 (the \2)/p' |
			sed 's/ (the settings file)$/ (settings.txt)/; s/ (the start file)$/ (a start file)/' |
			grep -v '^HALO2_PORT_DATA_CHECK \|^HALO2_PORT_DRIVE_D \|^HALO2_PORT_COPY_IMAGE '
		put_image_setting
	elif [ "$settings" ] && [ -r "$settings" ]
	then
		print_line "(the game's program does not start, so these are the lines of settings.txt)"
		tr '\r' '\n' < "$settings" | sed -n 's/^[ 	]*\([A-Z][A-Z0-9_]*\)[ 	]*=[ 	]*\(.*[^ 	]\)[ 	]*$/\1 = \2/p' | while IFS= read -r setting
		do
			case ${setting#* = } in
			*[!0-9.x+-]*) case ${setting#* = } in auto | vulkan | software | pulse | alsa | first | host) ;; *) setting="${setting%% = *} = (a text, left out here)" ;; esac ;;
			*.*.*.*) setting="${setting%% = *} = (an address)" ;;
			esac
			print_line "$setting"
		done
	else
		print_line "(not known: the game's program does not start, and there is no settings.txt)"
	fi
}

# Prints the text of report.txt. The 1 of its "text form 1" tells whoever gets the
# text which form it has. pc-check.txt has the same number in its first line, and so
# have the two texts of Windows (windows/report.h and pc_check.c). It goes up when
# the text gets another form
whole_report()
{
	print_line "A report on Halo 2 (native port), for whoever helps you (text form 1)

It holds which build this is, the settings you changed, the last two games' logs and what
the check of this PC found. You can read all of it before you send it. Your name, this PC's
name, your folders, network addresses and serial numbers were taken out: words in brackets,
such as (user), (home) and (address 1), stand where they were. Nothing in it comes out of
the game's files, but for a few numbers of your map packs: sizes, versions and the maps' own
numbers. Should you see a name in it that you don't want to send, delete it.

Made on $(date '+%Y-%m-%d at %H:%M') by make-report.sh.

==== The build ===="
	{
		if [ -r "$own/version.txt" ]
		then
			# A name can straddle the cut. Only pass on whole lines.
			head -c 2000 "$own/version.txt" | awk '{ size += length + 1; if (size <= 2000) print }'
		else
			print_line "(version.txt is not here, so the source it was made from is not known)"
		fi
		if [ "$program" ] && [ -r "$program" ]
		then
			cksum < "$program" | {
				read -r sum size
				print_line "The game's program: ${program##*/}, $size bytes, checksum $sum (cksum)"
			}
			if [ "$start_build" ] && [ "$build" != "$start_build" ]
			then
				print_line "NOT OF ONE BUILD: the program is ${build:-one with no name}, play.sh is $start_build"
			else
				print_line "The build's name: ${build:-none}"
			fi
		else
			print_line "The game's program is not here, or cannot be opened."
		fi
		print_line ""
		print_line "==== Settings that are not the game's own ===="
		settings_text=$(settings_part)
		print_line "${settings_text:-none: every setting is as the game has it by itself}"
		log_part "The last game" log.txt
		log_part "The game before it" log-before.txt
		print_line ""
		print_line "==== The check of this PC ===="
		printf '%s' "$report"
	} | names_out
}

# leaves the text beside this file, or in the folder of the saves where this one
# takes no file. $here is where it lies, and empty where neither took it
write_text()
{
	here=$(dirname "$0")
	name=pc-check.txt
	text=$report
	if [ "$whole" ]
	then
		name=report.txt
		learn_names
		text=$(whole_report)
	fi
	text=${text%"$newline"}
	printf '%s\n' "$text" 2> /dev/null > "$here/$name" && return
	here=$nearest
	printf '%s\n' "$text" 2> /dev/null > "$here/$name" || here=
}

say_where_it_is()
{
	if [ "$whole" ] && [ "$here" ]
	then
		printf '\nThese words, the last games'"'"' logs, your settings and the build are in %s:\n' "$here/$name"
		printf 'that is the file to send. Your name, your folders, network addresses and serial numbers were left out of it.\n'
		printf 'Open it and read it first, if you like.\n'
	elif [ "$here" ]
	then
		printf '\nThe same words are in %s: that is the file to send.\n' "$here/$name"
	fi
	[ -r "$own/by-hand.txt" ] && printf 'What only a person can see is listed in by-hand.txt, a line for each.\n'
}

# Shows $said, which names folders, on the screen, and adds it to $text for the
# message window. No file to send has it. With --report it does nothing
say_aloud()
{
	[ "$said" ] && [ -z "$whole" ] || return
	said="
What is wrong with your game's files (this part is not in the file):

$(printf '%s\n' "$said" | fold -s -w 90 | sed 's/ *$//; s/^/  /')
"
	printf '%s' "$said"
	text=$text$newline${said%"$newline"}
}

# Shows the text in a message window when there is a desktop and the words above
# went where nobody reads them: to no terminal, no pipe and no file. (Older
# desktops collect every program's words in the file .xsession-errors, which
# nobody reads, so that one does not count)
show_window()
{
	read_by_somebody=
	{ [ -t 1 ] || [ -p /dev/stdout ] || [ -f /dev/stdout ]; } && read_by_somebody=1
	case $(readlink "/proc/$$/fd/1") in
	*/.xsession-errors*) read_by_somebody= ;;
	esac
	[ -z "$read_by_somebody" ] && [ "$DISPLAY$WAYLAND_DISPLAY" ] || return
	title="Halo 2 (native port)"
	# the desktop's own kind first, as for the game's messages (port/runtime/player.c)
	case ${XDG_CURRENT_DESKTOP:-} in *KDE*) viewers='kdialog zenity' ;; *) viewers='zenity kdialog' ;; esac
	for viewer in $viewers xmessage
	do
		command -v $viewer > /dev/null || continue
		case $viewer in
		zenity)
			{
				[ "$whole" ] && [ "$here" ] && printf 'The file to send is %s. This is what it holds:\n\n' "$here/$name"
				printf '%s\n' "$text"
			} | zenity --text-info --title "$title" --width 860 --height 640
			;;
		kdialog)
			# (it shows a file)
			[ "$here" ] || continue
			window=
			[ "$said" ] && [ -z "$whole" ] && window=$(mktemp 2> /dev/null) && printf '%s' "$text" > "$window"
			kdialog --title "$title" --textbox "${window:-$here/$name}" 860 640
			[ "$window" ] && rm -f "$window"
			;;
		xmessage)
			[ "$whole" ] && text="The file to send is ${here:+$here/}$name. Open it and read it first, if you like."
			xmessage -center -title "$title" "$text"
			;;
		esac > /dev/null 2>&1
		break
	done
}

# ---- the check, step by step ----

know_system
put "What check-pc.sh found on this PC, for the game's port (text form 1)"
put ""
put "This file holds no name of a user or of this PC, no network address, no folder's name and"
put "nothing out of the game's files, so it can be sent as it is."
[ "$root" ] && put "" && put "A test of the check itself: parts of this PC were replaced by stand-ins."
look_at_system
look_at_32_bit
look_at_window
look_at_graphics
look_at_sound
look_at_gamepads
find_saves
look_at_saves
look_at_last_game
look_at_program
find_copy
look_at_executable
look_at_films
say_what_to_do

printf '%s' "$report"
write_text
say_where_it_is
say_aloud
show_window
# (for the file to send, that it is there is what counts)
[ "$whole" ] && { [ "$here" ]; exit; }
[ $failures = 0 ]
