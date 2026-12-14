Burnout Recompilation 0.2.0 for Windows
=======================================

A native PC build of Burnout (Xbox, Criterion Games / Acclaim, 2002),
recompiled from your own copy of the game. No game data is included: the
first time you start it, it asks for your Burnout (USA) disc image and
builds the game from it, on your computer.

What's new in 0.2.0
-------------------
- A Mods page in the game: Options, then Mods, on the title screen or
  in the pause menu. Every change applies at once, even in the middle
  of a race. See "Mods" below.
- Widescreen: the cameras see more of the road at the sides, for a
  16:9 screen. The HUD and menus can keep their 4:3 shape or stretch.
- Field of view, and Boost view: how far the view widens when you
  boost.
- Resolution up to 4x, changed while you play.
- Play on the keyboard and mouse, with the keys and buttons you choose,
  and steer with the mouse if you like. See "Playing on the keyboard".
- The first start after updating rebuilds the game from your disc
  image once. This takes a few minutes.

In 0.1.1: the game no longer runs too fast on monitors above 60 Hz, and
a rare freeze (picture stopped, sound still playing) was fixed.

What you need
-------------
- Windows 10 or 11, 64-bit
- A graphics card with Direct3D 11
- Your own Burnout (USA) Xbox disc image (.iso)
- About 6 GB of free disk space for the one-time build
- An Xbox-style controller is recommended

Starting
--------
Keep the whole folder together (Burnout.exe needs the tools folder
beside it). It runs from anywhere, but the one-time build is faster from
a local disk than from a network share.

1. Run Burnout.exe.
   (Windows may warn that it is from an unknown publisher: choose
   "More info", then "Run anyway".)
2. First time only: choose your disc image and press Continue. The game
   is built from it. This takes a few minutes and happens once.
3. Press Play.

Later launches go straight to the menu. Updating to a new release
rebuilds the game once, the same way.

Options
-------
- Brightness: Original, in the middle, is the game's own picture. Move
  the slider left for a darker picture, right to lighten the dark parts.
- Resolution: 1x is the Xbox's own 640 x 480, 2x (the default) is
  1280 x 960, 3x is 1920 x 1440. Higher is sharper and needs a faster
  graphics card.
- Run the graphics chip on its own thread: on by default, and much
  faster. Turn it off only if the game hangs or draws wrongly.
- Full screen: fills the screen, with black bars at the sides on a
  widescreen monitor so the picture keeps its shape (Widescreen in
  Mods fills a 16:9 screen). F11 or Alt+Enter switches at any time, in
  the game as well.
- Saved games folder: where your saves are kept. Choosing a new folder
  does not move saves already made; copy them across yourself. "Open
  folder" shows the current one.

On a laptop with two graphics chips, the launcher asks Windows for the
faster one.

Mods
----
In the game: Options, then Mods, on the title screen or in the pause
menu. Every change applies at once and is kept for next time.

- Display: Resolution (1x to 4x), Widescreen (more of the road at the
  sides, for a 16:9 screen), HUD (with Widescreen: the original 4:3
  shape, or stretched to fit), Brightness, Generated mipmaps and
  Anisotropic filter (smoother and sharper textures).
- Camera: Field of view (wider or narrower than the game's own) and
  Boost view (how far boosting widens the view; 100% is the original).
- Effects: the haze over the road ahead: how thick, how far, how light.
- Keys and More controls: see "Playing on the keyboard".
- Restore Defaults puts every mod back.

Where things are kept
---------------------
%LOCALAPPDATA%\BurnoutRecomp\
    settings.ini   the disc image you chose, and your Options
    work\          the extracted game and the build (delete it to rebuild)
    logs\          launcher, build and game logs; please include the
                   newest ones with any bug report
    saves\         saved games, unless you choose another folder in
                   Options

Close the game window to quit (Alt+F4 in full screen).

Controls in the menus: mouse, keyboard, or an Xbox-style controller
(D-pad or left stick to move, A to choose, B to go back).

Playing on the keyboard
-----------------------
A controller is recommended, but the keyboard works too, and alongside
a controller.

    Accelerate          W or Up arrow
    Brake / reverse     S or Down arrow
    Steer               A and D, or the Left and Right arrows
    Boost               Space or Left Shift
    Look back           R (hold it)
    Change camera       C
    Horn                H
    Gear up / down      E / Q (with the manual gearbox)
    Pause               Esc

In the game's menus: the arrow keys or W A S D move, Enter or Space
chooses, Esc or Backspace goes back.

To change a driving key, go to Options, Mods, then Keys (or More
controls), on the title screen or in the pause menu. Choose a row, press Enter,
then press the new key. Left and Right pick a row's first or second
key; while it waits, Delete clears the key and Esc leaves it as it was.
A key already used by another row moves to the new one. Restore
Defaults on the Mods page puts every key back.

The default letters follow where the keys sit on the keyboard: on an
AZERTY keyboard Accelerate is Z, Steer left Q and Gear down A.

The mouse: a row takes a mouse button (left, right, middle and the two
side buttons) or a turn of the wheel the same way it takes a key. A turn
of the wheel is a short press, good for Change camera, the gears or the
horn. Mice with more buttons usually let their own software send keys
from them, and those work too.

Mouse steering (Mods, More controls; off at first): moving the mouse
left and right turns the wheel, and it stays turned until you move the
mouse back, like holding a steering wheel. Mouse sensitivity sets how
far it turns. In a race the pointer is hidden and kept in the window;
menus and the pause menu give it back. A steering key steers while you
hold it and puts the wheel back in the middle.
