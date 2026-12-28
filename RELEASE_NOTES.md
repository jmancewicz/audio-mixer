# Release Notes

## 1.2.0

![Audio Mixer 1.2.0 showing stem waveforms above a drum score](docs/screenshot-1.2.0.png)

### Score view
- If a folder contains a MusicXML score (`.musicxml`, `.mxl`, or `.xml`), the score appears below the waveforms.
- Choose which instrument part to show and which measure lines up with the play-start marker.
- The current measure is highlighted in blue and stays in view during playback and when you move the playhead. Timing follows the score's tempo changes, repeats, and numbered endings.
- Click a measure to move the playhead to its start, double-click to loop it, and shift-click another measure to extend the loop.
- The measures inside the current loop are highlighted on the score.
- Drag the bar between the waveforms and the score to resize either pane.
- Drum flams and ruffs are drawn as standard grace-note ornaments, and drum parts are shown without key signatures.
- Annotations that appear twice at the same point in a measure are drawn once.

### Mixing
- **Volume keys:** Ctrl-click a waveform to add volume automation to that track in 5% steps. Drag a key to move it, or select it and press `Delete` to remove it.
- **Normalize:** Scales every track so the loudest sample reaches full scale.
- **Master gain:** A new knob sets the overall gain from 0.00 to 2.00. Double-click it to reset to 1.00.
- **Undo and redo:** Mix edits can be undone with `Cmd` + `Z` and redone with `Cmd` + `Shift` + `Z` or `Cmd` + `Y`. Both are also in the new Edit menu.

### Changes and fixes
- Go to start moved from `Return` to `,` (comma).
- Going to the start now scrolls the timeline so the playhead is visible.
- Clicking a waveform while holding a modifier key no longer moves the playhead or changes the loop.

## 1.1.0

### Browse Roots
- Each project in **File > Browse Roots** now shows how many audio files it will load, such as `Freight Train Shuffle Stems (5)`. Duplicate files and a full-song bounce are left out of that count.

### Logic projects
- MP3 files inside Logic projects now load, and projects that contain only MP3s appear in Browse Roots.
- When every file shares the same prefix, track labels show only the instrument name, such as `Drums` instead of `My Song_Drums.aif`.

## 1.0.0

- Initial release of Audio Mixer.
