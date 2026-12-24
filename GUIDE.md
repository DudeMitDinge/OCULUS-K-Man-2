# K-Man 2 user guide

New here? Install it, then build [your first kick](#your-first-kick). It takes five steps. Everything after that is for looking things up.

- [Install](#install)
- [Your first kick](#your-first-kick)
- [Find your way around](#find-your-way-around)
- [Work with the curves](#work-with-the-curves)
- [Leave room for the bass](#leave-room-for-the-bass)
- [What the knobs do](#what-the-knobs-do)
- [Presets, A and B](#presets-a-and-b)
- [Get it into your track](#get-it-into-your-track)
- [If something doesn't work](#if-something-doesnt-work)

## Install

1. Close your DAW and run the [installer](https://github.com/DudeMitDinge/OCULUS-K-Man-2/releases/download/v1.0.2-preview.1/OCULUS-K-Man-2-1.0.2-Windows-x64.msi). It needs administrator access.
2. Open your DAW, rescan your plugins if needed and load OCULUS K-Man 2 on a MIDI track. In Ableton Live, the VST3 system folder has to be switched on.
3. Turn your monitors down. Click **Preview**, press Space in the plugin window or play a note.

## Your first kick

We start with nothing special and end up with a tight 200 BPM kick. To type a value, click the number and press Enter when you're done. You can write decimals with a point or a comma.

### 1. Drop the pitch

Open the preset list and choose **01 INIT**. Set **Start** to 7400 Hz and **vSweep** to 0.157.

High to low, very fast. That's pretty much all a kick is.

![Step 1: the pitch falls from 7400 Hz](docs/step-1.jpg)

### 2. Type the low end

In the table on the right, click the **End** row. Set the pitch to 29.14 Hz and the time to 124.8 ms.

That's an A sharp, by the way. You can also pick the note under **Root note**.

![Step 2: typing 29.14 Hz into the table](docs/step-2.jpg)

### 3. Keep it short

Set **Tail** to 15 ms and **Decay** to 26 ms. The dashed line shows the fade.

![Step 3: a short tail and decay](docs/step-3.jpg)

### 4. Give it a body

Switch to **Amp**. Double-click the line in three different places, starting on the right. You should now see five rows in the table. Type these values from top to bottom:

| Point | Time | Gain |
|---|---|---|
| Start | 0 ms | -2.93 dB |
| P1 | 0.49 ms | -4.5 dB |
| P2 | 4.99 ms | 0 dB |
| P3 | 48.93 ms | 0 dB |
| End | 124.8 ms | -inf |

The volume dips right at the start and is back up after 5 milliseconds. At the end it goes all the way down, so the next sound has room.

![Step 4: the volume curve with five points](docs/step-4.jpg)

### 5. Add the click

Switch to **Noise** and stay on **Classic**. Set **Volume** to -30 dB and **Duration** to 25 ms. Then turn the **Synth** knob to -8 dB.

![Step 5: a short burst of noise](docs/step-5.jpg)

Done. Now load **06 HITECH-TIGHT** and compare. It's the same kick.

Drag the **WAV** button onto an audio track and you're back to writing music.

## Find your way around

![The K-Man 2 window with numbers](docs/tour.jpg)

1. **Pitch, Amp and Noise** switch between the three curves. **Waveform** shows or hides the wave behind them.
2. **The curve.** Drag the points, bend the lines.
3. **The table.** The same points as numbers.
4. **The knobs** for everything you reach for all the time.
5. **Sample click.** Drop in a short sound of your own.
6. **Root note** tunes the end of the kick.
7. **Presets.** Click the name to open the list.
8. **A and B** hold two versions of your sound.
9. **Preview** plays the kick. **WAV** saves it, or you drag it out.

## Work with the curves

| You want to | Do this |
|---|---|
| Move a point | Drag it. Hold Shift for small moves |
| Type a value | Click the number. Enter applies, Escape cancels, Tab jumps to the next one |
| See every digit | Shift-click the number |
| Add a point | Double-click in the graph or use **Add point** |
| Remove a point | Right-click it, or select it and press Delete. Start and End always stay |
| Bend a line | Hold Shift and drag the line up or down |
| Make it straight again | Shift-click the line |
| Undo | Use the arrow at the top or Ctrl+Z |

**Log time** gives the first few milliseconds more space, because that's where the punch lives. **Linear** shows time evenly. The switch only changes the view, never the sound.

## Leave room for the bass

Put a point where your bass comes in and close the little padlock. Now change the sweep and that point keeps its time. The sweep just has to stay longer than that. Points without a lock move along.

![A pitch point locked at 75 milliseconds](docs/lock.jpg)

Here's when the first sixteenth note after the kick arrives:

| Tempo | First sixteenth |
|---|---|
| 145 BPM | 103.4 ms |
| 160 BPM | 93.8 ms |
| 180 BPM | 83.3 ms |
| 200 BPM | 75 ms |
| 220 BPM | 68.2 ms |

## What the knobs do

**Pitch**

- **Start** and **End** are the first and the last frequency.
- **Sweep** is the time it takes to get from one to the other.
- **vSweep** sets how fast the pitch falls. Once you bend the line or add a point, the knob turns into **Curve** and bends the line you selected.
- **Tail** holds the last note after the sweep.

**Volume**

- **Decay** fades out the end of the kick. Type milliseconds or a percentage.
- **Shape**, on the Amp page, sets how it fades. 0 is a straight line, 1 drops faster at first.
- **Synth** and **Noise** are the levels of the two layers.
- **Drive** adds saturation to everything. At zero it does nothing at all.

**Noise**

- Pick **Classic, White, Pink, Brown or Blue**, then set volume and duration.
- **Main Env** makes the noise follow the decay of the kick instead of its own duration.
- The **filter** can be low pass, high pass or band pass. **Follow** moves it with the MIDI note.

**Sample click**

- Drop in an audio file, then set its level and its position. It can be up to two seconds long.

## Presets, A and B

- Click the preset name for the factory sounds and your own. **Save as** keeps your kick together with its click sample.
- Copy your kick to the other slot, change something, then switch between **A** and **B** and keep the better one.
- Your DAW project remembers both slots.
- Your presets are in `%LOCALAPPDATA%\OCULUS\K-Man 2\Presets`. Paste that into the Explorer address bar to get there.

## Get it into your track

**As audio.** Drag the **WAV** button onto an audio track, or click it to save the file. You get one mono hit as 32-bit float in the sample rate of your project. Dragged files stay in `%LOCALAPPDATA%\OCULUS\K-Man 2\Exports`, so collect your project files before you move or delete anything there.

**With MIDI.** Every note plays the same kick, no matter how hard you hit the key.

- Turn on **Keytracking** if the kick should follow the note.
- A short note still plays the whole kick. Turn on **MIDI stop** in your DAW's plugin parameters to end it with the note.
- A new kick normally cuts off the one before. Turn on **Polyphony** in the same place if they should ring over each other.

## If something doesn't work

**The plugin window stays empty.** Install the [Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/) (x64, Evergreen).

**Windows warns you about the installer.** It isn't signed yet. Compare the file with the [checksum](https://github.com/DudeMitDinge/OCULUS-K-Man-2/releases/download/v1.0.2-preview.1/SHA256SUMS.txt) if you want to be sure.

**K-Man 2 doesn't show up.** Rescan your VST3 plugins. The file should be at `C:\Program Files\Common Files\VST3\OCULUSKMan2.vst3`.

**Fast rolls get too loud.** With **Polyphony** on, overlapping kicks add up. Turn it off, turn down **Synth** or shorten the **Tail**.

**You want to remove it.** Close your DAW and uninstall OCULUS K-Man 2 in the Windows settings. Your presets and exported files stay.

Still stuck? [Write me on GitHub](https://github.com/DudeMitDinge/OCULUS-K-Man-2/issues).
