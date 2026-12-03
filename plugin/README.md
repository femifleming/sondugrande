# sondugrande plug-in

Sondugrande inside a DAW, as a **VST3** and a **CLAP** (macOS universal, Windows 64-bit, Linux x86-64): draw where the sound moves, in a 3D room, and hear it there, in Ambisonics up to 7th order, on headphones or on loudspeakers.

![the plug-in](../docs/manual/plugin.png)

It is the application's engine and room, ported to C++ (JUCE, with CLAP through [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions)); the Python application is unchanged beside it.

## How it works

- **The sound is your track.** The last few seconds that come in (*Sound length*, 1–20 s, 8 by default) are SoundGrain's table; **Freeze** holds them. The floor shows them, left to right, as SoundGrain draws its sound.
- **Every trajectory is a stream of grains and a source in space** (up to 16, as the app). Its ball walks the trajectory one point per timer tick (25 ms by default, per trajectory under *Selected trajectory*); where the ball is on the floor picks where in the sound the grains are read (left to right) and SoundGrain's Y-axis transposition (back to front, 0 to 1 by default, as SoundGrain); where it is in the room is where the stream is heard.
- **Space**, as the app: level by 1/distance (*Rolloff*), a propagation delay that Doppler-shifts moving sounds, air absorption, a sound passing your head spreads round it, *Source spread*, *Grain scatter* (the grains land on a ring round the ball), a room reverb from all round, and the scene turned by an angle or steadily.
- **Out**, chosen with *Output*: *Ambisonics* (ACN / SN3D, AmbiX, for the IEM and SPARTA decoders), *Binaural* (the app's 7th-order magnitude-least-squares decoder fitted to the KEMAR head), *Stereo* (two virtual cardioids), *Loudspeakers* (the app's AllRAD decoders for its 14 layouts, from Stereo and Quad to 7.1.4, Dome 8+4+1 and Sphere 24). **Auto** (the default) sends Ambisonics on a track with 4 or more channels and headphones on a stereo track.

## High resolution

- **7th order by default** (64 channels). VST3 and CLAP open with a 64-channel Ambisonic output; whatever the track gives, the highest order that fits comes out (16 channels: 3rd order), and a CLAP host can also pick 6th to 1st order or stereo from the port configurations. Headphones decode all 64 channels, loudspeakers the order chosen, the stereo pair up to 3rd order (it hears only W and Y).
- **Places every 32 samples**, gains, delays and filters gliding per sample between (the app moves its sources once per timer tick and glides from tick to tick): a fast trajectory stays smooth at 7th order.
- Grains and the Doppler delay are read with 4-point Hermite interpolation.
- The headphone decoder is a fast convolution over fixed blocks of 256 samples, which is the plug-in's latency (reported to the host).
- Cost, one Apple M-series core, 16 trajectories all moving, 7th order: 7.5 % sending Ambisonics, 9.6 % on headphones, 7.2 % on an octagon of loudspeakers (`SondugrandeTest`).

## Drawing

- **Views**: 3D (right-drag or Alt-drag turns it, the wheel comes closer), Top, Front, Side. **Shapes**: Free, Circle (drag out the radius), Line.
- Drag in the room to draw on the floor at the pen's height (in Front and Side, on the plane through you facing you). **Cmd** (macOS) or **Ctrl** while drawing, or with the wheel, lifts the pen straight up or down, as in the app.
- Drag a trajectory's numbered square to move it; click it to select it. **Delete** (or Backspace) removes the selected one, **Clear** all of them.
- The trajectories are saved with the session.

## Build

```sh
git submodule update --init --recursive      # JUCE and clap-juce-extensions, in third_party/
cmake -S plugin -B build-plugin -DCMAKE_BUILD_TYPE=Release
cmake --build build-plugin --config Release --target Sondugrande_VST3 Sondugrande_CLAP SondugrandeTest
build-plugin/SondugrandeTest_artefacts/Release/SondugrandeTest      # the checks (a folder argument keeps the renders)
```

The VST3 and the CLAP are in `build-plugin/Sondugrande_artefacts/Release/`. Copy them to your plug-in folders (macOS `~/Library/Audio/Plug-Ins/VST3` and `.../CLAP`; Windows `C:\Program Files\Common Files\VST3` and `...\CLAP`; Linux `~/.vst3` and `~/.clap`). On Linux you need the ALSA, JACK, X11, FreeType and fontconfig headers.

`plugin/tools/gen_tables.py` writes `Source/BinauralData.h` and `Source/SpeakerData.h` from the application's own `sondugrande/ambi.py` (needs pyo), so the two decode alike. The CLAP wrapper is patched at configure time for Ambisonic ports (`cmake/ClapAmbisonic.cmake`).

The [build workflow](../.github/workflows/build.yml) builds the plug-in on macOS, Windows and Linux, runs its checks, pluginval (VST3) and clap-validator (CLAP), and keeps the archives.

GPL version 3 or later, as Sondugrande and SoundGrain.
