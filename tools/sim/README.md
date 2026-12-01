# WiiMC+ simulator

Draws WiiMC's screens on the PC, with **the same drawing code as on the Wii**
(libwiigui, look, FreeTypeGX, the bar of the areas...), to see a change of
the look in seconds instead of building the Wii version and running Dolphin.

- `include/`: the part of libogc the drawing code uses (types, GX, gu),
  declared as on the Wii; `gx_soft.cpp` does the GX calls in software into
  a 640x480 picture (textures in the chip's tiles, bilinear, TEV modulate /
  replace / passclr, alpha blending).
- `sim_stubs.cpp`: what the code calls but does not draw (locks, memory
  areas, remote, screen size). Data only.
- `sim_main.cpp`: puts a screen together and writes a PNG.
- `datafiles.py`: the pictures, fonts and languages built in, as the Wii build.

Build and run (Linux, g++, freetype, libpng):

    tools/sim/build.sh
    tools/sim/build/wiimc-sim elenco out.png

Checked against Dolphin: the list of SMB > Video differs in about 300
pixels of 190000 (the mouse arrow of the photo and the edges of letters).

Next: the screens are put together inside the menu's loops (menu_browse.cpp
and the others), mixed with what they do. One at a time their building part
goes to a function used by both the Wii and the simulator, so the
simulator never has a copy of a screen.
