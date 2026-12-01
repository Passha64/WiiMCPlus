#!/bin/sh
# WiiMC+ simulator: builds tools/sim/build/wiimc-sim on the PC (Linux, g++,
# freetype, libpng). Only the files that changed are compiled again.
set -e
cd "$(dirname "$0")/../.."
S=source
B=tools/sim/build
INC="-Itools/sim/include -I$B/data -I$S -I$S/menu -I$S/main -I$S/libwiigui -I$S/settings -I$S/browser -I$S/utils -I$S/look -I$S/external -I$S/devices $(pkg-config --cflags freetype2 libpng)"
mkdir -p $B/obj
python3 tools/sim/datafiles.py . $B/data
[ $B/datafiles.o -nt $B/data/datafiles.c ] || gcc -c $B/data/datafiles.c -o $B/datafiles.o
# WiiMC's own files (the same as on the Wii), then the simulator's
FILES="$S/libwiigui/gui_element.cpp $S/libwiigui/gui_image.cpp $S/libwiigui/gui_text.cpp
$S/libwiigui/gui_imagedata.cpp $S/libwiigui/gui_button.cpp $S/libwiigui/gui_window.cpp
$S/libwiigui/gui_trigger.cpp $S/libwiigui/gui_tooltip.cpp $S/libwiigui/gui_scrollbar.cpp
$S/libwiigui/gui_filebrowser.cpp $S/libwiigui/gui_optionbrowser.cpp $S/look/look.cpp $S/look/look_infopopup.cpp $S/look/look_logo.cpp $S/look/look_images.cpp
$S/external/FreeTypeGX.cpp $S/external/pngu.c $S/menu/menu_drawimg.cpp $S/menu/menu_topbar.cpp $S/menu/menu_pathline.cpp $S/menu/menu_sortmenu.cpp $S/menu/menu_choicepanel.cpp
$S/menu/menu_player.cpp $S/menu/menu_audiobar.cpp $S/menu/menu_images.cpp $S/menu/menu_videobar.cpp $S/menu/menu_trackpanel.cpp $S/menu/menu_dialogs.cpp $S/menu/menu_settings.cpp $S/menu/menu_settings_items.cpp $S/menu/menu_settings_grid.cpp $S/menu/menu_letterjump.cpp $S/menu/menu_keyboard.cpp $S/menu/menu_credits.cpp $S/menu/menu_settings_network.cpp $S/libwiigui/gui_keyboard.cpp $S/libwiigui/gui_keypad.cpp
$S/menu/menu_calibrate.cpp $S/menu/menu_screenarea.cpp $S/settings/settings_levels.cpp $S/utils/gettext.cpp $S/main/keys.cpp $S/main/pointer.cpp
tools/sim/gx_soft.cpp tools/sim/sim_stubs.cpp tools/sim/sim_main.cpp tools/sim/sim_player.cpp tools/sim/sim_settings.cpp"
for f in $FILES; do
	o=$B/obj/$(basename $f | sed 's/\.[^.]*$//').o
	# again when the file or any header changed since
	if [ ! -f $o ] || [ $f -nt $o ] || [ -n "$(find $S tools/sim/include tools/sim/*.h $B/data -name '*.h' -newer $o 2>/dev/null | head -1)" ]; then
		case $f in
			*.c) gcc -std=gnu11 -DWIIMC_SIM -w $INC -c $f -o $o ;;
			*) g++ -std=gnu++17 -g -DWIIMC_SIM -DSIM_DIR="\"$PWD/tools/sim\"" -fpermissive -w $INC -c $f -o $o ;;
		esac
	fi
done
g++ $B/obj/*.o $B/datafiles.o $(pkg-config --libs freetype2 libpng) -o $B/wiimc-sim
echo "tools/sim/build/wiimc-sim ready"
