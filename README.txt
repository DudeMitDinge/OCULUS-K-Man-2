OCULUS K-Man 2 · 1.0.2
Kick synthesizer for Windows x64 | VST3 instrument
Copyright 2026 OCULUS

GET STARTED

Close your DAW before installing or updating. The unsigned installer
requires administrator access.

The editor needs the Microsoft Edge WebView2 Runtime. If the editor
cannot open, install the x64 Evergreen Runtime from Microsoft.

    https://developer.microsoft.com/microsoft-edge/webview2/

Open OCULUS K-Man 2 on a MIDI track. In Ableton Live, enable the VST3
system folder and rescan plug-ins if necessary. Start with a low monitor
level. Click Preview, press Space with the editor focused or play a note.

    Instrument   %CommonProgramFiles%\VST3\OCULUSKMan2.vst3
    Guide        %ProgramFiles%\OCULUS\K-Man 2
    Presets      %LOCALAPPDATA%\OCULUS\K-Man 2\Presets
    WAV drops    %LOCALAPPDATA%\OCULUS\K-Man 2\Exports

MAKE A KICK

01 INIT starts with a 100 ms sweep from 1 kHz to 55 Hz and a 300 ms
tail. Turn up Noise for a transient. For a shorter example, open the
preset list and choose 06 HITECH-TIGHT. Try it at 200 BPM.

Pitch     Start and End set the first and last frequencies. Root note
          tunes End by note and octave. With two points, vSweep sets
          the shape of the pitch fall. Tail holds the final pitch.
Amp       Edit the level along the sweep. Decay fades the body over
          the final part of Sweep plus Tail. Enter ms or a percentage.
          Shape ranges from a linear fade at 0 to a faster fall at 1.
          The dashed trace includes the fade.
Noise     Choose Classic, White, Pink, Brown or Blue. Set level and
          duration independently. Main Env uses the main decay. Off
          bypasses the filter. Follow tracks the MIDI note for the
          filter, independently of pitch keytracking.
Click     Drop a short audio file onto Sample click, or click to choose
          one. Use a file up to two seconds long. Adjust level and offset.
Drive     Saturates the sum. At zero the signal passes through unchanged.
          Oversampling defaults to 4x. Leave headroom for overlapping
          tails, especially when playing rapid rolls.

EDIT PRECISELY

Drag a point or click its value to type. Shift-click a value for full
precision. Use a comma or decimal point. Enter applies, Escape cancels
and Tab advances to the next field.

Double-click a curve to add a point. Shift-drag a segment to bend it.
Shift-click the line to straighten it in the current view. Select an
interior point and press Delete to remove it. A padlock holds the point
at its time in milliseconds when you change Sweep. Unlocked points
move proportionally. Use A and B to compare two versions of a sound.

MIDI, PRESETS AND WAV

Keytracking is off by default. Switch it on to transpose End relative
to Reference note, initially MIDI 60. With MIDI Stop off, a short note
plays the kick to the end. Enable Polyphony in the host to let earlier
kicks ring out. Velocity does not change the kick level.

Save as stores the active slot and its click sample in an .okick2 file.
Load file opens .okick2 files. Both slots and their click samples are
stored with your DAW project.

Click WAV to save a single mono Float32 hit at the project sample rate.
Drag WAV onto an audio track to place it in the arrangement in a host
that accepts file drops. Track effects are separate. The host may keep
a reference to the WAV in Exports. Collect your project media before
moving or deleting exported files.

To uninstall, close the DAW and remove OCULUS K-Man 2 from Windows
Installed apps. Your personal presets and exported files stay in place.

LICENSE

OCULUS K-Man 2 is distributed under the GNU Affero General Public
License, version 3 only. See AGPL-3.0.txt and the third-party notices.
The complete build source is a separate download for this version.

https://github.com/DudeMitDinge/OCULUS-K-Man-2/releases/download/v1.0.2-preview.1/OCULUS-K-Man-2-1.0.2-Windows-x64-Source.zip
