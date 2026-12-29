# String Pad for Valeton GP-200

A synth string pad driven by your guitar. The effect listens to what you play,
recognises the notes and plays them on a built-in string machine, with soft fade
in and fade out. Your guitar tone is not processed into the pad; the strings are
synthesised from scratch.

**Requirements:** Valeton GP-200 (not LT / JR) running
[Custom firmware](https://github.com/Goaltoday/GP-200-FIRMWARE-MODS) **0.8.4 with FX Lab**.
This is unofficial, experimental firmware. Use it at your own risk and back up first.

## Controls

| Control | What it does |
|---|---|
| Mode | 0: chord + bass, revoiced in a fixed register. 1: the pitches you actually play |
| Fade In / Fade Out | How softly the strings appear and disappear |
| Tone | Dark to bright |
| Ensemble | String machine chorus and stereo width |
| Octave | -1, 0, +1 |
| Reverb | Hall around the strings |
| Mix | Balance. 0-50: guitar unchanged, strings come up. 50-100: strings full, guitar fades out |
| Freeze | Holds the current chord so you can play over it |
| FS Freeze | 1: the block footswitch toggles Freeze instead of bypass (the pad stays on) |
| Sens | Note detection sensitivity. Raise it if quiet playing gives no strings |

## Install

1. Download `StringPad.fxlab` and `LICENSES.txt` from [`dist/`](dist/).
2. Open the [GP200 Custom Editor](https://github.com/Goaltoday/GP200_Custom_Editor) ("Load FX Lab") or the FX Lab
   loader from the SDK and pick a factory effect to replace.
   The module needs a destination with room for about 4.7 KB: for example the reverbs
   Tube Spring, Amp Spring, Concert or Shimmer. See `dist/destinos.json` for the full list.
   The replaced effect is gone in **all** presets.

## Good to know

- Works best with ringing chords and arpeggios. Fast riffs and heavy distortion in front of it confuse the detection.
- The strings start shortly after the attack (about 0.1 s in PC simulation).
- Estimated DSP load about 17 % (emulation estimate, not measured on hardware).
- Mix 50 plays both signals at full level, so it is louder than the dry guitar.

## Demo

[Watch the demo video](demo/StringPad-demo.mp4) (about 1 minute): String Pad running on a GP-200,
with the knobs being turned in the GP200 editor.

## Build from source

Get FX Lab Open SDK 1.0 (in the firmware repository), copy the `StringPad/` folder to
`projects/StringPad` inside the SDK and run:

```
.\fx.cmd build StringPad
```

## Licence and credits

MIT, see [LICENSE](LICENSE). Built with the FX Lab Open SDK. Code written with the help of
Claude (Anthropic). Independent hobby project, not affiliated with or endorsed by Valeton.
