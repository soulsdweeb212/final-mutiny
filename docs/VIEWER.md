# The asset viewer

`viewer` is the first program that draws with the game's own code. It loads a model, an effect sprite or a picture
from your ROM with the game's loader, turns it into display lists with the game's own functions, compiled from the
decompilation, and draws those lists with LibUltraShip, in the game's 480x240 picture shown at 4:3, like hello. It
shows that the game's display-list functions work on a 64-bit PC, and it is where you can watch them work, command by
command.

It has three subjects:

- **A corner of the ring, from its three parts**: each a mesh with its own texture and palette, turning slowly. They
  are the parts the game's `func_8001B548` builds each corner from: the meshes 0x54B, 0x54C and 0x54D (its table
  `D_800500A0`), with the palettes 0x7F7, 0x7F9 and 0x7FB (`D_800500B0`), each part's texture the id after its
  palette. Mesh 0x54B is the post. The viewer calls this subject the model, after its option `--model`, which can also
  show one part alone, or any other model.
- **An effect sprite**, one frame of the sprite animations that the game plays in a match: the texture 0x10B4 (4-bit
  palette indices) with the palette 0x10A7 (16 entries), which the game turns into IA16, a grey level and a
  transparency for each entry. They are what the game loads into its sixth sprite slot, which sprites of kind 6 use,
  and the viewer draws the sprite as one of kind 6.
- **A TEX picture**, one of the game's 2D pictures: by default resource 0x458A, 320x240 with 256 colours, drawn in the
  middle of the frame.

The viewer is built when the build includes the game's code ([GAME_CODE.md](GAME_CODE.md) says when it does) and
LibUltraShip, so CI, which has no game code, does not build it.

Adapted from Turnbuckle Dive's docs/VIEWER.md (MIT, Copyright (c) 2026 soulsdweeb212), as the viewer itself is.

## Running it

From this repository's folder, after `cmake --build --preset debug`:

```
cd build/debug
./viewer
```

It looks for the ROM as `final-mutiny-match` does: the path given as the last argument, else the file named by `FM_ROM`,
else `baserom.z64` in the current folder, else in the decompilation's folder. It writes `logs/viewer.log`,
`viewer.cfg.json` and `imgui.ini` beside itself, in its build folder. The check (`--check`) writes its own,
`logs/viewer-check.log` and `viewer-check.cfg.json`, and opens a small window, 480x360, the smallest it works at: so it
neither opens at the size the viewer's window was last given, which may fill the screen, nor changes that size.

| Command | What it does |
|---|---|
| `./viewer` | the corner of the ring, turning half a degree per frame |
| `./viewer --angle 120` | the corner at a fixed angle, in degrees, about the vertical axis |
| `./viewer --model 0x54B 0x7F8 0x7F7` | a model: a mesh, its texture and the texture's palette (here the post alone) |
| `./viewer --model 0x54B 0x7F8 0x7F7 0x54D 0x7FC 0x7FB` | a model of several parts, three ids for each |
| `./viewer --sprite` | the effect sprite 0x10B4 with its palette 0x10A7 |
| `./viewer --sprite 0x10B3 0x10A6` | another effect sprite: a texture and its palette |
| `./viewer --picture` | the TEX picture 0x458A |
| `./viewer --picture 0x4589` | another TEX picture |
| `./viewer --frames 600` | draws 600 frames, then exits |
| `./viewer --screenshot corner.png` | draws three frames and saves the third as a PNG file, then exits |
| `./viewer --dump` | draws one frame and prints its display lists (below), then exits |
| `./viewer --check` | the check (below) |

Ids are written in hex with `0x` or in decimal. `--model` takes up to 12 parts, as the ring's four corners of three
parts each are twelve of the game's model records. The viewer checks each id before the game's code sees it: an id that
is not one of the game's (1 to 0x4C02), or a resource of another kind than the option needs (a picture given as a mesh,
a palette too short for its texture, a mesh larger than the game's 0x600-byte mesh buffer, and so on), ends it with a
message that says what is wrong. A screenshot shows the game's data from your ROM: save it in the build folder, as
above, or anywhere outside the repository (git ignores PNG files). If the file is there already, it is only replaced
when it is a PNG file; any other file stays as it is, and the viewer says so and ends with exit code 1.

## How it draws the model

For each part, `viewer/viewer_game.c` calls the game's functions in the order the game calls them when it builds a
corner of the ring:

1. `func_8000C398` loads the mesh into the game's mesh buffer (`D_800698F0`, 0x600 bytes) and builds the part in one
   block of the game's heap (`func_8000C314`): its vertices, which `func_8000C1A8` unpacks from the mesh, its triangle
   list, which `func_8000BEB0` writes, and a material list without a texture (`func_8000F278`).
2. `func_8000CA18` loads the texture and its palette (`func_8000C8CC`) and writes the material list again with them
   (`func_8000E784`, in the mode the game uses for the ring's parts).

The material list sets the render state: the texel times the shade colour, which comes from the vertices' colours,
opaque, texels whose alpha is 0 left out, and no depth buffer. It loads the palette and the texels and branches to the
triangle list, which turns on back-face culling. So the viewer draws the parts as the game does: one after another, in
list order, a later triangle covering an earlier one. For each part the viewer's frame loads the vertices (`G_VTX`) and
calls the material list (`G_DL`), as the scene node the game hangs the part on does.

What the viewer sets itself, because the game code that sets it for the game's frame does not run on the PC yet: one
cycle, textures on, shading without lighting, palettes read as RGBA16, perspective-correct texture coordinates, the
viewport, and the camera's two matrices. It also samples textures without filtering, its own choice, so that every
texel shows as a block of one colour, which `--check` can then compare pixel by pixel.

The camera has no perspective. It puts the middle of the box around all the parts' vertices at the middle of the
picture and scales the model so that the ball around it from there is 200 picture pixels high. The game's picture is
480x240 shown at 4:3, so its pixels are 1.5 times as tall as they are wide, and the camera allows for it: the model
keeps its shape on screen.

## How it draws an effect sprite

The game's `func_80023E9C` loads each effect sprite's texture and palette into a pair of buffers (`func_8000F944`),
turns the palette into IA16 (`func_80010800`, mode 1: each entry's green channel becomes its grey level, and its
transparency follows from it), and makes the four vertices all its sprites share with `func_8001072C`, a square around
the origin. `func_8002365C` draws a sprite: it sets the primitive colour of the sprite's kind, which it takes from four
tables of one byte per kind (red, green, blue and alpha, `D_80052CC4` to `D_80052CDC`), and calls `func_80023250`,
which writes the sprites' render state (the texel blended over what is behind it by its alpha, with the N64's dithered
alpha test for kinds 0 to 5 and none for the others), their colour combiner (the texel times the primitive colour) and
the commands that load the palette and the texels. Then it adds its own commands: the palette type IA16, the four
vertices, two triangles, and the palette type RGBA16 again.

`func_80023E9C` and `func_8002365C` cannot be compiled yet (they keep the sprites in arrays sized for the N64's 4-byte
pointers), so `viewer/viewer_game.c` and the viewer's frame do their steps, in their order and with their commands, and
call the game's `func_8000F944`, `func_80010800`, `func_8001072C` and `func_80023250` for the work. The colour comes
from the game's tables, read from your ROM when the program starts (`src/game_vars_fill.c`): for kind 6, orange, (255,
96, 0), at three quarters' strength (alpha 191). The camera faces the sprite.

## How it draws a picture

A TEX picture is a 16-byte header (its size, its bits per texel and its number of colours), its palette, and its
texels. The game finds its pictures in overlay 1's picture cache, which the port cannot run yet, so the viewer loads a
picture with the game's loader into a block of the game's heap and reads it as overlay 1's `func_800E0680_ovl1` does.
The loader turns the header's three 16-bit numbers into the PC's byte order
(src/res_convert.c, RES_MENU_PICTURE), as overlay 1's code reads them as plain numbers, so the viewer reads them so.

The viewer then writes the commands with which overlay 1's `func_800DC3C0_ovl1` draws a picture at its own size: a call
of overlay 1's render settings for pictures (`D_F3780`, six commands that clear the depth buffer and culling, read
palettes as RGBA16, set the colour combiner and turn texture perspective on; the viewer reads them from your ROM and
checks their opcodes), the palette's load, texture perspective off, and the tiles of `func_800DACD8_ovl1`, which cuts
the picture into tiles of 64 texels by 48 rows (24 for 8-bit pictures) and draws each with a texture rectangle;
`func_800E1448_ovl1` writes the commands that load each tile. Before them the frame sets what the game's frame holds
then: one cycle, the texel blended over what is behind it by its alpha, no alpha test, and the primitive colour. The
combiner fades the texel towards the environment colour by the primitive colour; the viewer gives it black, opaque,
which leaves the texel as it is. As for the model, the viewer does not filter the texels. A picture taller or wider
than the frame starts at the frame's edge on that side and shows as much of it as fits.

## The check: viewer --check

`viewer --check` draws each subject, reads its picture back from LibUltraShip's framebuffer, and compares it with a
reference that `tools/viewer_ref.py` computes from your ROM. That tool is a second, separate reader of the same data,
written in Python from the formats: it shares no code with the game's C. From the data it works out the colour each
pixel must have, following the way the N64 draws: where the camera puts each vertex, which triangle covers each pixel
(the last one the lists draw there, back faces left out for the model), the texel each pixel shows, its shade colour
for the model, and how the texel's colour is blended. The check compares:

1. For each part of the model, the vertices that the game's `func_8000C1A8` decoded with the tool's decode of the
   part's mesh, field by field.
2. For each part, the triangles in the game's triangle list (`func_8000BEB0`) with the tool's, in order. Unless every
   part's vertices and triangles match, nothing is drawn.
3. The camera the viewer fits over the vertices of all the parts with the tool's: its middle exactly, and its radius
   to within a hundred-thousandth of it (the two programs may round its square root differently). Unless it matches,
   nothing is drawn either.
4. Every pixel of the model at -60 degrees, and again at 120 degrees, the other side, so that every triangle the
   camera sees from behind in one picture faces it in the other; a line for each part then says how many of its
   triangles face the camera in at least one of the two (the post's flat top and bottom are seen edge-on, so they face
   it in neither). For the second picture Fast3D draws at 2.5 times the window's resolution instead of twice (or at
   1.75 times, near its limit of 4320 rows), so that it sizes its framebuffer again, as when someone stretches the
   window (the case patch 0007 fixes); after the model it draws at twice again, so that the sprite and the picture are
   drawn after a resize too. The window keeps its size and place; the framebuffer lines of the output give each size.
5. Every pixel of the effect sprite.
6. Every pixel of the picture, which the tool works out tile by tile as the N64 draws it (its comments say how).
7. The picture again, after the check makes every entry of its palette red in memory, as the game changes palettes
   where they are. Fast3D must see that the palette changed and decode the picture again (patch 0009): every pixel
   that shows the picture must be red.

Each pixel must have the colour the tool works out, and pixels where the tool says the background shows must not be
drawn. Where a triangle's edge or a texel's edge passes close to a pixel's middle, the tool allows the colour on each
side, because the framebuffer pixel that is read back for a picture pixel does not have its middle exactly there (the
check needs a framebuffer of at least 960x480 pixels; it draws at twice the window's resolution, in the picture's 4:3
shape, so a window at least 480 pixels wide and 360 high gives one (the check's window opens at that size), and as
Fast3D gives its framebuffer at most 4320 rows, the window must be at most 2160 high, or 2880 wide when it is taller
than 4:3; the tool's comments give the distances). For the model, the shade colour the GPU works out between the
vertices may also differ a little from the tool's, so the tool allows the shades near its own. A colour may be 1 off in
each of its red, green and blue (5 bits each as they read back), because LibUltraShip scales 5-bit colours to 8 bits
for the GPU; so a shade that differs by less than about a tenth goes unseen on the corner's dark textures, and one that
differs by more fails the check. Each line of the check's output says what was compared and whether it passed; the
viewer ends with exit code 0 when all passed, and 2 when one failed. All subjects need the ROM, and the check exits
with code 77 when it finds none. A reference that is not what the check expects (written by an older or newer tool, or
changed by hand) ends the check with a message naming the part that is wrong.

Four tests run it, after one another, and a fifth one is about the screenshot. From this repository's folder:

```
ctest --preset debug -R viewer
```

| Test | What it does |
|---|---|
| `viewer_reference` | runs the tool, which writes `viewer_ref.json` in the build folder |
| `viewer_check` | runs the check against it; it must pass |
| `viewer_wrong_reference` | runs the tool with `--wrong-picture 0x4589`, which writes `viewer_ref_wrong.json`: the same reference, except that the picture 0x458A is given the pixels of the picture 0x4589 |
| `viewer_check_detects_change` | runs the check against the wrong reference; it must end with exit code 2 and say that picture 0x458A is not drawn as the reference shows it (`tools/expect_exit.py` checks both) |
| `viewer_screenshot_keeps_file` | asks for a screenshot into a text file; the viewer must refuse it with exit code 1 |

The same by hand, from this repository's folder:

```
python3 tools/viewer_ref.py ../source/baserom.z64 --out build/debug/viewer_ref.json
cd build/debug
./viewer --check --reference viewer_ref.json
```

The tool's options choose other subjects: `--model MESH TEX PAL [MESH TEX PAL ...]` (the parts of a model, three ids
for each; the ROM goes before this option, which takes every id after it), `--angle DEG` (the first of the model's two
angles, -60 when not given), `--sprite TEX PAL` and `--picture ID`. The reference holds data decoded from your ROM, so
`--out` must name a file in the build folder, which git ignores.

In the `asan` preset, the viewer's checks run without LeakSanitizer, because the GPU driver and SDL's sound thread keep
a few blocks to the end that the program cannot free (hello shows the same ones). To see LeakSanitizer's report, run
the check by hand in `build/asan`; each block it lists names the library it came from.

## The frame's commands: viewer --dump

`viewer --dump` draws one frame, then prints every command of its display lists in the order Fast3D, LibUltraShip's
renderer, runs them: its address, its two words, and its name as Fast3D knows it. A list that a `G_DL` calls is
indented under it; a `G_DL` that branches (`DE01`) goes on in its target at the same depth, because the target's
`G_ENDDL` returns past the branch. A `G_VTX` is followed by the vertices it loads. The two words after a `G_TEXRECT`
are its texture coordinates, which it reads itself; they are marked so. From `build/debug`:

```
./viewer --dump
./viewer --dump --sprite
./viewer --dump --picture
```

For the model, the frame has a `G_VTX` and a `G_DL` to the game's material list for each part. The start of the
post's material list looks like this (the addresses differ from run to run):

```
0x...  DE000000 0000...  G_DL  (call)
    0x...  D7000002 00000000FFFFFFFF  G_TEXTURE
    0x...  E200001C 000000000F0A7008  G_SETOTHERMODE_L
    0x...  FC127E24 00000000FFFFF3F9  G_SETCOMBINE
```

`src/frame.cpp` (`WalkDisplayList`) walks the lists the way Fast3D's interpreter steps through them, so the dump lists
exactly the commands Fast3D runs.

## The debug menu and the Gfx Debugger

In the viewer's window, F1 shows or hides a menu bar. Quit, at its right-hand end, closes the viewer, and while the bar
shows the mouse cursor stays visible. Its Debug menu opens and closes three of LibUltraShip's windows:

- **Console**: LibUltraShip's command console.
- **Stats**: the time each frame takes, and the frames per second.
- **Gfx Debugger**: the frame's display lists as a tree.

In the Gfx Debugger, the Debug button freezes the viewer on the frame it has just drawn: it shows that frame's commands
as a tree, in which a `G_DL` opens into the list it calls. Clicking a command draws the frame only up to that command,
so you can see what each one adds. Resume Game lets the viewer go on. Command names come from LibUltraShip; the texts
of the commands' fields need LibUltraShip's option `GFX_DEBUG_DISASSEMBLER`, which this build leaves off.

## Stepping through the game's functions

In VS Code (the README says how to set it up), with a Debug build:

1. Open one of the game's files with File, Open File, for example the decompilation's `src/main/func_8000C1A8.c`.
2. Click left of the line `n = src->count & ~0x80;` to set a breakpoint.
3. In the Run and Debug view, choose "Debug asset viewer" and press F5. The viewer stops there while it unpacks the
   vertices of the model's first part (and, each time F5 is pressed again, of the next part). The Variables view shows
   `src`, the mesh's header (its scale, its count of vertices, its origin); F10 runs one line, and the Call Stack view
   shows that `viewer_part_load` called the function, through `func_8000C398`.

The same from a terminal, with gdb, from `build/debug` (where the viewer then writes its log and settings). This stops
where the function starts, runs on by two lines, prints the mesh's header, then shows the calls that led there:

```
gdb -ex 'break func_8000C1A8' -ex run -ex 'next 2' -ex 'print *src' -ex backtrace --args ./viewer --frames 100
```

For the post it prints `scale = 9` (the scale less one), `count = 16` and `unk2 = 20` (the triangles). gdb then waits
at its `(gdb)` prompt: `continue` runs on, to the next part, and `quit` ends.

## Where the viewer's code is

| File | What it holds |
|---|---|
| `viewer/main.cpp` | the program: its options, the frames, `--check` and `--dump` |
| `viewer/viewer_game.c` | the calls into the game's functions, compiled with the game's settings |
| `viewer/viewer_rom.c` | opening the ROM, reading ids, and checking each resource's kind |
| `viewer/viewer.h` | what the three files share, in plain C types |
| `tools/viewer_ref.py` | the check's reference, computed from the ROM |
| `tools/expect_exit.py` | runs the check against the wrong reference and checks that it fails as it should |
| `src/game_data.c`, `src/game_vars_fill.c` | the game data the game's functions read, copied from your ROM when the program starts |
| `src/context.cpp` | LibUltraShip's start-up, shared with hello |
| `src/frame.cpp` | matrices, reading the picture back, screenshots, and the walk through a frame's lists |
| `src/debug.cpp` | the F1 menu bar and the Gfx Debugger's frozen frame |
