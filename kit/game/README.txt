Tales of Innocence R - built with Project Nativ from your own copy of the game
==============================================================================

This folder contains the game. It is for your own use only: do not share or upload it.

PLAY
  Open TalesOfInnocenceR.exe. Diagnostic tools are available in the tools folder.
    tools\Debug-Crash.cmd, tools\Debug-FSR.cmd   diagnosis runs (more detail in the log)

KEYS (change them in F1 > Shortcuts)
  Tab toggle fast-forward (set the speed in Performance); Backspace is Vita Select
  F1  menu (Display, Audio, Controls, Shortcuts, Cheats, Performance, Help)
  F2  stats: off, FPS only, full (FPS, frame time graph, GPU, CPU, RAM)
  F3  internal resolution
  F4  FSR on/off (when FSR 3.1 is chosen in Display > Anti-aliasing)
  F9  reload custom textures
  F1 > Display > Menu language switches the menu between the seven setup languages.

60 FPS
  The patch is built in for field and battle gameplay. Menus and movies may retain their original timing.

CUSTOM TEXTURES (Vita3K packs)
  Put them in textures\import\PCSG00009 and enable F1 > Display > Custom textures.
  Export textures (PNG) in the same page writes the game's textures to textures\export\PCSG00009.

CHEATS
  Put VitaCheat codes for JP 1.00 in cheats\PCSG00009.psv and toggle them in F1 > Cheats.
  Only writes to the game's data segment are applied. Back up your saves before using cheats.

FILES
  fs\savedata0    your saves: back up the entire folder. Import Vita3K saves by copying SlotParam_X.bin and
                  the matching TOI_DATA file with their original names. Older Recomp saves also load.
  settings.ini    your settings
  logs\           session.log (the last run) and session.prev.log: send these when reporting a problem.
                  build.txt records the selected image.
  fs\app0         the game's data (decrypted from your copy)

The controller's buttons are positional: the bottom face button confirms.
Running the setup again with this folder rebuilds the program and keeps your saves and settings.
Keep _build if present: with "Keep build files" fs\app0 links into it.
