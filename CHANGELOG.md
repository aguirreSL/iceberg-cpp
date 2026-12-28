# Changelog

## Unreleased

### App

- File > Open Example opens four stimuli ready to render: a phrase of speech in the three
  simulated rooms of Iceberg MATLAB (no reverberation, 0.5 s and 1.1 s), one of them moving
  once round the listener. The audio is built into the app (`examples/audio`).
- The window has three steps, picked in a bar at its top: Room, Stimuli and Session.
- Room holds what the whole experiment plays in: the audio device, the loudspeakers, the
  calibration and the angle convention. An edit there goes to every stimulus, and a new
  stimulus takes the room. The experiment file is unchanged (it still keeps these per
  stimulus); a file whose stimuli differ opens as it is and the page says so.
- Stimuli holds the list and the selected stimulus. Its signal and its room impulse
  response are picked from two lists, to which several files are added at once; a pick
  changes nothing until "Assign to this stimulus" gives the two picks to the selected
  stimulus or "New stimulus" makes one from them with the angle and level shown. The lists
  are saved with the experiment. Below them are the IR's format, position, level and
  movement.
- The movement has its own editor, opened by "Edit movement...": the points as a list, a
  time and an angle each, typed in place and removable one by one; a pad to place the
  next point; and the same path as text. The page keeps one line that says how the source
  moves. While Listen movement plays, the source on the pad follows the path.
- Experiment files are schema 1.5: they also hold the two lists of files (`signal_files`,
  `ir_files`). Older files open as before. The two render options
  (`dserFactor`, anechoic case) and Clear buffer are behind Advanced. The buttons are now
  Render and Listen, with Render movement and Listen movement while the stimulus has a
  path.
- Room has a loudspeaker test: a quiet burst of noise on each loudspeaker in turn, by
  output channel, with the one playing lit on the drawing.
- Session shows the stimulus playing and how far it is, Play sequence, Stop and Next,
  what happens after each stimulus (play the next at once, pause some seconds, or wait
  for Next) and a "Ready to run" list: the renders, the device's outputs against what the
  room needs, and the calibration; a check that is not met opens the page where it is put
  right. Space plays and stops, the right arrow is Next. Stop, Next, the output and Render
  all also stay in the top bar on every page.
- Output, in the top bar, is one of Loudspeakers, Stereo and Binaural, in the place of the
  Prep mode button: Stereo is the preparation mode (saved with the experiment, as before).
- Binaural: Listen, Listen movement and the sequence on
  headphones, each loudspeaker of the render heard from its direction around a head. The
  head is a head and torso simulator (Bruel & Kjaer 4128-C) measured in an anechoic room,
  one direction every 15 degrees. It is a preview: the head does not follow the listener's
  and the level is not calibrated. It also plays live.
- The list has one button, Add; rename, duplicate and remove are on the right-click menu
  and reordering is by dragging. The Remove, Duplicate, Up and Down buttons are gone.
- A row of the list has two lines: the stimulus's name, and the signal and impulse response
  it plays, or which of the two it still lacks. Delete removes the selected stimulus,
  Cmd/Ctrl+D duplicates it and Cmd/Ctrl+R renders it. On Session the list is the sequence
  and cannot be edited.
- The Stimuli page shows the selected stimulus's own signal and impulse response at the
  top, with each file's channels, length and rate; the two lists are under "Experiment
  files", say how to fill them while empty and take files dropped on them. Render is
  enabled once the stimulus has both files.
- "Last render" draws the render's channels, one lane each, with its peak in dBFS, beside
  the notices.
- Room says, beside the audio device, when the device has fewer outputs than the room has
  loudspeakers; its drawing of the loudspeakers takes the free part of the page.
- A new stimulus is named "Stimulus N" (it was "Slot N"). The status bar reads in words
  ("2 of 3 rendered, 1 to render", "Early/late split 11.0 ms") and shows only the values
  it has. The window has a smallest size, 1000 by 720.
- Colours: the accent is kept for a page's main button, the selection and the drawings;
  the page and the loudspeakers output that are on show as a neutral segment. The small
  texts in amber and green, the hints of an empty list and the text on a selected row are
  darker in the light theme (contrast of 4.5 or more), a selected row also carries a bar
  of the accent, sliders use the palette and fields have a stronger outline.

### Packages

- Windows: a zip with the app, for machines that do not allow a downloaded `.exe`
  (`Iceberg-windows.zip`, also attached to the 0.2.0 release).
- The Windows installer installs only the app, its licence and the third-party notices;
  the 0.2.0 installer also copied the headers and libraries of JUCE and GoogleTest.

## 0.2.0 (beta)

The first public version: the Iceberg method of Iceberg MATLAB v1.0.0 as a C++ library
and a standalone app for macOS, Windows and Linux.

### Render

- Iceberg MATLAB v1.0.0's render: the impulse response split at its centre time, VBAP
  for the direct sound and early reflections, first-order Ambisonics for the late
  reverberation, the room calibration of both paths, and the `dserFactor` and anechoic
  options.
- Its input handling: FuMa, AmbiX and N3D impulse responses of any order, either azimuth
  convention, a signal at another rate resampled as MATLAB's `resample`, and MATLAB's
  warnings as notices.
- Checked against reference data from Iceberg MATLAB: a 5-degree sweep in three rooms,
  layouts of 4, 8 and 24 loudspeakers and every stage of the chain, to the rounding of
  32-bit floats. Each run of the tests writes a page with every measured error against
  its limit.

### App

- Stimuli as a list of slots, each an impulse response, a signal, a source angle and a
  level (dBFS, or dB SPL with a room calibration), played one by one or in sequence. The
  signal can be WAV, AIFF, FLAC, Ogg Vorbis or MP3 (MP3 on macOS and Windows).
- Four loudspeakers at 0, 90, 180 and 270 degrees without a layout file; larger rings
  from a layout file in either of two formats (`examples/layouts`), with example
  calibrations (`examples/calibration`).
- A position pad that shows the loudspeakers and lights the pair VBAP pans on.
- Prep mode: any stimulus in stereo on headphones.
- Export of a render as a 32-bit float WAV file, one channel per loudspeaker.
- Light and dark themes, following the operating system or fixed in View > Appearance.

### Experimental

- Room calibration by measurement (Calibration > Calibrate room): the microphone factor
  with checks of the calibrator recording, each loudspeaker's response and equalisation
  (with a plot of the response before and through it), and the level alignment. It
  matches MATLAB on simulated devices and has not been run with real hardware.
- Moving sources: Live mode (the source follows the pad while it plays) and programmed
  trajectories of `time:angle` points. Held still they reproduce the static render; a
  moving source has no MATLAB counterpart.
