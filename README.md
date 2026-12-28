# Audio Mixer

A small macOS app for practicing along with multitrack stems. Point it at a folder of audio files (or a Logic Pro project) and it shows one waveform per track, lets you mute, solo and re-balance them, slow the music down without changing pitch, loop a section, and play a count-in before the song starts.

![Audio Mixer showing five stem tracks](docs/screenshot.png)

Built with C++17 and [JUCE](https://juce.com).

## Features

- **One row per track**: waveform, mute (`M`), solo (`S`) and volume box for each audio file, all sharing a single playhead so tracks stay in sync.
- **Folders and Logic projects**: open any folder of audio, or a `.logicx` package (the AIFF and MP3 files in its `Media/Audio Files` are used).
- **Root folders and Browse Roots**: save the folders that hold your audio projects, then open any project from the File menu in two clicks.
- **Slow-down practice**: playback speed from 10% to 100% in steps of 5%, with pitch preserved.
- **Loop region**: drag on a waveform to set in/out points; playback loops between them.
- **Play-start marker**: a green marker that "go to start" jumps to, and that the count-in leads into. Faded green lines to the left of the marker show the count-in beats.
- **Count-in**: a box you can switch on or off, with a configurable number of beats (0 to 32) at a tempo of 1 to 720 BPM, with a flashing LED and a beep. The track plays during the count-in, starting far enough before the play-start marker that the marker lands on beat count + 1, so a pickup before the first beat is heard.
- **Zoom and pan** the shared timeline.
- **Export**: writes the current mix as playback would sound, from start to end, to a WAV file. With loop in and out points, it exports the range between them. Otherwise it runs from the play-start marker to the end, and includes the count-in, with any pickup, when count-in is on. Mute, solo, volume, normalize, master gain and playback speed are applied.
- **Output device selection** from the Audio menu, with automatic reconnect after sleep/wake and when the system default output changes.
- **Per-folder memory**: mix, loop, play-start, zoom, count-in and tempo are saved with the audio.
- **Score**: if the folder contains a MusicXML file (`.musicxml`, `.mxl`, or a `.xml` score), the parts are listed under the waveforms. Choose the instrument to display and the measure that lines up with the play-start marker. The score is engraved with Verovio in the lower half of the window. Drag the bar between the waveforms and the score to change that split. While audio plays, or when the playhead is moved, the matching measure is highlighted and scrolled into view, using the tempi written in the score and following its repeats and numbered endings. Click a measure to move the playhead to its start, double-click a measure to loop it, and shift-click another measure to extend the loop through that measure. The measures inside the current loop are highlighted in the same color as the loop on the waveform.

![Audio Mixer showing stem waveforms above a MusicXML drum score](docs/screenshot-1.2.0.png)

*A MusicXML drum score below the waveforms, with the current measure highlighted in blue.*

## Using it

1. Choose **File > Open Directory...** (or **Open Recent**) and select a folder of audio or a `.logicx` project.
2. Press `Space` to play. Click a waveform to move the playhead.
3. Drag across a waveform to loop a section; shift-click to set where the song "starts".
4. Tick **Count-in** to get a count-in whenever playback begins from the start marker.

### How files are picked

- Supported formats are whatever JUCE's basic formats can read (AIFF, WAV, MP3, OGG, FLAC, and so on). Plain folders include MP3 files. Logic projects load AIFF and MP3 from `Media/Audio Files`.
- If several files share a basename (for example `Bass.aif`, `Bass.ogg`, `Bass.wav`), only one is used, preferring AIFF, then OGG, then WAV.
- If the shortest filename is a prefix of every other filename (a full-song bounce next to its stems), it is skipped.
- Tracks are sorted by natural filename order.
- Track labels are the file names. In a Logic project with more than one audio file, if every file has the same prefix up to and including its last underscore and the same extension, the label shows only the text between them. For example, `My Song_Vocals.aif` and `My song_Drums.aif` are labelled `Vocals` and `Drums`. Saved track settings still use the full file names.

## Keyboard

| Key | Action |
| --- | --- |
| `Space` | Play / pause |
| `,` | Go to the play-start marker. If audio is already playing and the count-in is on, the count-in plays, with the track audio underneath, and the marker is reached when the count finishes. |
| `C` | Clear the loop in/out points |
| `T` | Swap solo and mute: every soloed track becomes muted and every muted track becomes soloed. Tracks with neither are left alone, and nothing happens if no track is soloed or muted. Handy for flipping between hearing only one instrument and hearing everything except it. |
| `F` | Toggle full screen |
| `Delete` | Delete the selected volume key |
| `Cmd` + `Z` | Undo the last mix edit |
| `Cmd` + `Shift` + `Z` or `Cmd` + `Y` | Redo |
| `Option` + `Left` / `Right` | Nudge the loop **in** point earlier / later |
| `Cmd` or `Ctrl` + `Left` / `Right` | Nudge the loop **out** point earlier / later |

Nudges move by one pixel at the current zoom level, so zooming in gives finer control. Plain arrow keys are left alone so a focused slider or number box keeps its normal behavior.

Undo covers mute, solo, track volume, volume keys, the `T` swap, loop in/out points (including clearing and nudging them), the play-start marker, speed, normalize, master gain, and the count-in controls. A drag or a slider move is one step. Moving the playhead, zooming, panning and full screen are not undone. Opening a folder starts a fresh undo history. While a number box has keyboard focus, `Cmd` + `Z` undoes the text you are typing instead.

## Mouse and trackpad

All of these act on any track's waveform; the loop, marker and playhead are shared by every track.

| Gesture | Action |
| --- | --- |
| Click | Move the playhead to that point (all tracks) |
| Drag | Set the loop region from where you pressed to where you release |
| `Shift` + click | Set the play-start marker at that point |
| `Shift` + drag | Move the play-start marker as you drag |
| `Ctrl` + click | Add a volume key to that track at that time and level (see below) |
| Click a volume key | Select it (shown in orange); press `Delete` to remove it |
| Drag a volume key | Move it in time and level, between its neighbours |
| Two-finger scroll up / down | Zoom the timeline in / out around the pointer |
| Two-finger scroll left / right | Pan the timeline |
| Pinch | Zoom in / out around the pointer |

### Volume keys

Each track can have volume automation. `Ctrl`-click in a waveform to add a key: the top of the waveform is full volume and the bottom is silence, in steps of 5%. Keys are drawn as circles joined by lines. Between keys the volume changes linearly; before the first key and after the last it stays at that key's level. The curve is only drawn on tracks that have keys. The automation is multiplied by the track's volume box, applies to playback and Export, and is saved with the folder.

Other controls:

| Control | Action |
| --- | --- |
| `|<` button | Go to the play-start marker (same as `,`) |
| Normalize | When checked, scales every track, muted or not, so the loudest sample reaches full scale. Unchecking restores the previous levels. Saved with the folder. |
| Gain knob | Master gain from 0.00 to 2.00, applied after track volume and normalize. Double-click to reset to 1.00. Saved with the folder. |
| Play / Pause button | Same as `Space` |
| `M` / `S` buttons | Mute / solo a track |
| Volume box | Track volume (type a value or drag) |
| Count-in checkbox | Turns the count-in (sound and LED) on or off; the LED, Count and Tempo are greyed out while it is off. Saved with the folder. |
| Count `-` / `+` or typed value | Count-in beats, 0 to 32 |
| Tempo `-` / `+` or typed value | Count-in tempo in BPM, 1 to 720 |
| Speed slider or typed value | Playback speed, 10% to 100% in steps of 5% |

## Menus

- **File**: Open Directory..., Open Recent, Browse Roots, Root Folders..., Export...
- **Edit**: Undo, Redo
- **View**: Full Screen
- **Audio**: System Default, plus every available output device. The choice is remembered; "System Default" follows whatever macOS is using.
- **Help**: Audio Mixer Help opens a window with the key, mouse and control reference.

## Root folders and Browse Roots

If your projects live under a few parent folders (for example `~/Music/Logic` or a drive of session folders), tell the app about them once and open projects from the menu instead of through the file browser.

- **File > Root Folders...** opens a dialog for managing the list of root folders. **Add...** opens a folder browser (directories only, and you can pick several at once). Select a root and use **Remove** (or the Delete key), **Move Up** or **Move Down** to change the list and its order. Duplicates are ignored, and a root that no longer exists is shown in red as "(not found)". Changes are saved immediately.
- **Depth** in that dialog is how many folder levels below each root Browse Roots searches. The default is 2, which covers a root arranged as artist, then album, then projects. The maximum is 4. A depth of 0 lists only the root folder itself. The value is saved with the other app-wide settings.
- **File > Browse Roots** has one submenu per saved root, in the order set in the dialog. Each submenu follows the folders underneath that root, so an artist folder opens into its albums, and an album opens into its projects. Choose a project or folder to load it. If a folder can be opened and also contains more folders, its submenu starts with **Open this folder**. The folder that is currently open is checked. The list is rebuilt each time the File menu opens, so new folders show up without restarting.
- **Which folders are listed**:
  - The root itself, and folders down to the chosen depth, are candidates.
  - A regular folder is listed if it holds at least one audio file the app can read.
  - A Logic Pro project (`.logicx`) is listed only if its `Media/Audio Files` folder contains at least one AIFF (`.aif` or `.aiff`) or MP3. Projects with none of those are left out. A project is not searched further.
  - Logic projects appear without the `.logicx` suffix, so `Freight Train Shuffle Stems.logicx` reads as `Freight Train Shuffle Stems`. Choosing it still opens the full project.
  - Each project that can be opened shows, in parentheses, how many audio files would be loaded. Files that loading skips are not counted: duplicate basenames keep one file, and a full-track bounce is left out. For example, `Freight Train Shuffle Stems (5)`. The same count appears on **Open this folder**.
  - A folder that is not itself openable still appears as a submenu when something eligible is found underneath it. Folders with nothing eligible are left out.
  - Hidden folders are skipped, and each root shows at most 300 entries.
- **File > Open Directory...** starts in your first saved root when no folder is open yet.

## Count-in and the play-start marker

The count-in plays only when playback begins with the playhead sitting on the play-start marker (or when you press `,` during playback). The track audio plays during those beats, from far enough before the marker that the marker is reached on the beat after the last count. That way a pickup before the first beat is heard in time. The count-in stays entirely before the start marker. If the count-in begins before the start of the audio, that part stays silent until the audio is reached. Starting play from anywhere else just plays. When the song reaches the end and no loop is set, it restarts from the play-start marker, including the count-in. With a loop set, playback loops as usual.

On startup the playhead is placed at the loop in-point if a loop was saved, otherwise at the play-start marker.

## Saved settings

- `audio-mixer.json` is written inside the audio folder. It holds per-track volume, mute and solo, playback speed, loop points, play-start marker, timeline view, full-screen state, count-in beats and tempo. Folders without this file start from default settings.
- App-wide settings (recent folders, root folders, root search depth, preferred output device) live in `~/Library/Application Support/Audio Mixer`.

## Building

Requirements: macOS 11 or later, Xcode command line tools, CMake 3.22+.

```sh
# JUCE is expected at external/JUCE (it is not checked in)
git clone https://github.com/juce-framework/JUCE.git external/JUCE

cmake -B build
cmake --build build --config Release --target AudioMixer
```

The app is produced at `build/AudioMixer_artefacts/Release/Audio Mixer.app`. To install it locally:

```sh
cp -R "build/AudioMixer_artefacts/Release/Audio Mixer.app" /Applications/AudioMixer.app
codesign --force --deep --sign - /Applications/AudioMixer.app
```

There is also a `TimeStretcherSineTest` target for checking the time-stretching code with synthetic sine input.

## Source layout

| File | Role |
| --- | --- |
| `Source/Main.cpp` | Application entry point and main window |
| `Source/MainComponent.*` | UI, menus, key handling, transport, config and device handling |
| `Source/MixerEngine.*` | Audio callback, mixing, looping, count-in, wrap-around |
| `Source/TimeStretcher.*` | Pitch-preserving slow-down |
| `Source/TrackRowComponent.*` | One track row (name, M/S, volume, waveform) |
| `Source/WaveformComponent.*` | Waveform drawing, loop region, markers, mouse gestures |
| `Source/DirectoryLoader.*` | Finding, de-duplicating and loading audio files |
| `Source/MixerConfig.*` | Per-folder `audio-mixer.json` |
| `Source/AppSettings.*` | App-wide settings |
| `Source/SystemDefaultOutputWatcher.h` | Detects macOS default output device changes |
| `Source/RootFoldersDialog.h` | Dialog for adding, removing and reordering root folders |
| `Source/HelpWindow.h` | In-app help window (keys, mouse, controls) |
| `Source/CountInPanel.h`, `Source/CountInLed.h`, `Source/TransportIconButton.h` | Small custom widgets |
