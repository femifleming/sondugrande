# What's New

## Sondugrande, 3 Dec 2026: high resolution

- **7th order by default** (64 channels). The Ambisonic output takes the highest order that fits the
  output device instead of giving up (a 16-channel device gets 3rd order); with fewer than four
  channels it still falls back to Binaural.
- **Binaural at 7th order**: the magnitude-least-squares decoder is fitted to the KEMAR head at the
  full order, so it decodes all 64 channels (it read the first 16): its colour is within 2.0 dB of the
  measured ears on average (3.2 dB at 3rd order), 3.3 dB above 10 kHz (5.7 dB).
- **Less work for the same sound**: where the scene is decoded the equaliser runs after the decoder (2 to
  24 channels instead of 64), and Stereo, which hears only W and Y, runs its scene at up to 3rd order.

## Sondugrande, 19 Nov 2026

- **Ten more FX balls**, after Pinkie Pie's Balloon Palace (Snow, Heat, Rpeg Ring Mod, Spectral Gate,
  Wind, Fog) and Airwindows (Galactic, ToTape, Distance, Ensemble), in the FxBall menu below
  SoundGrain's ten.
- **The envelope window is legible in dark mode** (SoundGrain and Sondugrande): pyo's envelope editor
  cleared with the drawing context's default brush, which a dark appearance made dark, so the black
  envelope line all but vanished. It now clears with its own white panel.

## 6.1.0

### Installation

- Added pip installation with pyo, wxPython, and Markdown dependencies, plus a
  `soundgrain` command for launching the application from any directory.
- Added `soundgrain-register-desktop` to create a per-user application launcher
  on Linux, Windows, and macOS.
- Isolated installed resources so SoundGrain and Cecilia can share a Python
  environment.

### Microphone recording

- Added mono microphone recording directly into the sound table, with an
  adjustable duration and a live waveform display. Recording can run alongside
  trajectory playback, and captured audio can be saved when prompted.
- Added input-device selection in Settings and output-only fallback when the
  input device cannot be opened.

### Trajectories and drawing

- Added keyboard shortcuts to duplicate, flip, and rotate the selected
  trajectory, with rotation steps of 15, 5, or 1 degree. These edits support
  undo and preserve transformed circle and oscillation shapes.
- Added a **Var** tab for controlling each trajectory's width, variation speed,
  and blend between periodic and random motion. Wider trajectories appear as
  translucent bands, and the playback position moves within the band.
- Added horizontal canvas zoom around the pointer using vertical scrolling.
  Scroll horizontally or Shift+scroll to pan, and press Escape to restore the
  full view. The waveform shows more detail as you zoom in.
- Preserved variation settings when saving, copying, and memorizing
  trajectories, with defaults for projects created by earlier versions.

### Interface

- Added an **Open Recent** menu for quickly reopening projects.
- Moved audio, project, and recording options into a **Settings** window.
- Updated the interface to follow the system theme and improved the appearance
  of FX balls and the splash screen.
- Improved the layout of the Granulator and MIDI Settings windows.
- Made SoundGrain project files (`*.sg`) the default type in save dialogs.

### Fixes

- Fixed compatibility issues with wxPython 4.
- Fixed crashes and late audio callbacks when quitting, and ensured FX control
  windows close with the application.
- Fixed EQ and compressor knobs sending values during repaint.
