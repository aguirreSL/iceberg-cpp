# Example audio

The four files the app's *File > Open Example* uses. They are built into the app, which
writes them to its settings folder the first time the example is opened.

| File | What it is |
|---|---|
| `speech.wav` | A phrase of speech, 4.9 s, mono, 44.1 kHz, 16 bit. Recorded at the author's studio. |
| `room_anechoic.wav` | First-order B-format (FuMa) impulse response of a simulated room with no reverberation: `src/wavFiles/rt_00/BFormat1.wav` of [Iceberg MATLAB](https://github.com/aguirreSL/Iceberg). Render it with the anechoic case on (Advanced). |
| `room_rt05.wav` | The same for a reverberation time of 0.5 s (`rt_05`). |
| `room_rt11.wav` | The same for a reverberation time of 1.1 s (`rt_11`). |

All four are at 44.1 kHz. They are distributed under this repository's licence.
