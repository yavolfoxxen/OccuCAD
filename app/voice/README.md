# Voice entry

This module changes speech to numbers, variable names and commands. All the work occurs on the headset. It uses no internet connection.

## How it operates

1. `voice_input.gd` reads the microphone. `microphone.gd` opens, reads and closes it on a second thread. Android can need 0.1 seconds to open it, and the picture must not stop. The buffer of Godot has only 0.19 seconds of sound, so a slow picture must not delay the read.
2. The C++ library removes the silence and calculates sound features (`src/fbank.cpp`).
3. A speech model (28 MB) calculates the probability of each word part. ONNX Runtime runs the model.
4. A grammar permits only phrases that the app can use (`src/grammar.cpp`). Thus "for" cannot replace "four".
5. The library compares the permitted phrase with the free phrase. If the difference is large, the module refuses the phrase.
6. For a command, the grammar permits a short sound after the last word (`Grammar::noise()`). The model frequently hears "sweeper" for "sweep".
7. If the module refuses a command, `src/meaning.cpp` gives the similarity of each tool to the free words (`near`). The interface then asks "Did you mean...?". `scripts/meaning/README.md` tells how to make the files `model/meaning.bin` and `model/meaning.txt`.
8. `src/phrases.cpp` changes the words to text for the CAD core.

The library uses one worker thread. ONNX Runtime uses two threads for the model (`threads`). All of them have a low priority, so that the headset keeps its frame rate.

## Interface

| Member | Function |
|---|---|
| `is_available() -> bool` | True when the model is ready. The signal `ready_to_listen` also tells you. |
| `start_listening(mode: String)` | Starts the microphone. Modes: `number`, `name`, `command`, `value`, `size`. |
| `stop_listening()` | Stops the microphone after 0.25 seconds and calculates the result. |
| `cancel()` | Stops the microphone. There is no result. |
| `is_listening() -> bool` | True while the microphone is on. |
| `set_variables(names: PackedStringArray)` | Gives the variable names that the user can say. The module does this automatically if `/root/Main/Cad` exists. |
| `set_commands(phrases: Dictionary)` | Replaces the command list. Key: spoken phrase in lower case, without digits. Value: command id. |
| `auto_stop: bool` | If true, a pause of 1.2 seconds stops the microphone. Set it to false if the user holds a button to speak. The VR interface sets it to false. |
| signal `partial(text)` | The words up to now. |
| signal `result(mode, text, value)` | See the table below. |
| signal `failed(reason)` | A text for the user. |
| signal `level(value)` | The volume, 0 to 1. |
| signal `listening_changed(listening)` | True when the first sound arrives. Show "Speak now" at that time, or the first word can be lost. False when the microphone stops. |

| Mode | `text` | `value` |
|---|---|---|
| `number` | An `expr` text, for example `12.5 mm` or `width / 2` | The number from the core, or null |
| `name` | A correct variable name, for example `wall_thickness` | null |
| `command` | The words | `{"id", "name", "expr", "expr2", "expr3"}`. `expr2` and `expr3` are the second and the third size, or an empty text. |
| `value` | The words | The same fields. The id is `value` for a number (in `expr`), `ok` or `cancel`. Use this mode while the number pad is open. |
| `size` | The words | The same as `command`. The id is `value` for a number without a tool. Use this mode if the user can change a number now. |
| `shape` | The words | The same as `command`. The id is `sizes` for one to three sizes without a tool, and `sizes` has the list. Use this mode while a shape or a tool is in progress. |
| `pad_sizes` | The words | The same as `value`. The id is `sizes` for a size with a name, or for two or three sizes. Use this mode while the pad of a tool is open. |

Show the result to the user before you use it. Short words can sound almost the same.

## What the user can say

| Say | Result |
|---|---|
| "twelve point five", "two fifty", "one two five" | `12.5`, `250`, `125` |
| "five and a half", "one and three eighths inches" | `5.5`, `1.375 in` |
| "three quarters of an inch", "six foot two" | `0.75 in`, `74 in` |
| "an inch and a half", "two inches and three eighths" | `1.5 in`, `2.375 in` |
| "five sixty fourths of an inch", "two feet three and a half inches" | `0.078125 in`, `27.5 in` |
| "minus thirty degrees", "five thou" | `-30 deg`, `0.005 in` |
| "width divided by two", "half of the width" | `width / 2`, `0.5 * width` |
| "square root of two", "width squared" | `sqrt(2)`, `width^2` |
| "line", "draw a circle", "revolve" | command ids `line`, `circle`, `revolve` |
| "extrude ten millimeters" | id `pad`, expr `10 mm` |
| "box forty by twenty" | id `rect`, expr `40`, expr2 `20` |
| "box two by three inches" | id `rect`, expr `2 in`, expr2 `3 in`. One unit is for all sizes. |
| "box sixty by forty by twenty", "box width sixty depth forty height twenty" | only for the solid: id `box`, expr `60`, expr2 `40`, expr3 `20` |
| "box width sixty height twenty" | only for the solid: id `box`, expr `60`, expr2 is empty, expr3 `20` |
| "cylinder radius ten height thirty" | id `cylinder`, expr `10`, expr2 `30`. You can say the height first. |
| "cylinder diameter twenty height thirty" | id `cylinder`, expr `20 / 2`, expr2 `30` |
| "line ten millimeters forty five degrees" | id `line`, expr `10 mm`, expr2 `45` (the angle) |
| "ten millimeters forty five degrees" | only in the mode `shape`: `[{"name": "", "expr": "10 mm"}, {"name": "angle", "expr": "45"}]` |
| "hole diameter five depth twelve", "helix pitch five turns three" | id `hole`, expr `5`, expr2 `12`; id `helix`, expr `5`, expr2 `3` |
| "forty by twenty", "width forty height twenty", "diameter five depth twelve" | only in the modes `shape` and `pad_sizes`: the sizes in the spoken sequence. The name is empty if the user did not say it. |
| "set wall thickness to two point four" | id `var.set`, name `wall_thickness`, expr `2.4` |

`sizeRules()` in `src/phrases.cpp` has the size words of each tool. `expr` is a width, a length, the radius of a cylinder or a sphere, or the diameter of a circle or a hole.

`sizeNames()` has the names of the sizes that the user can say without a tool.

In the mode `shape`, degrees always give an angle. Between two lengths, the user must say "by", "and", a unit or a name, because "ten twenty" is not clear.

`takesValue()` in `src/understand.cpp` has the tools without a size. After these names, the grammar does not permit a number. When you add a tool without a size, add its id there.

If the user did not say a unit, the text has no unit. The VR interface then uses the unit that the user selected (`U.pad_input()`).

If the app refuses one word alone, `nearCommand()` in `src/understand.cpp` compares it with the one-word commands. It accepts a word with one different letter or with the same consonants. Thus "delight" starts "delete".

The voice training (`app/vr/voice_training.gd`) adds the texts that the model hears for the voice of this user. It does not change the model. It uses `heard`, the words without a list of the last sound. The interface puts the learned texts in the list for `set_commands()`. The file `user://voice_training.cfg` has only words.

- The model must hear a text two times, because the user can say a wrong word. For a command that removes something, the two texts must be equal.
- A learned text must not have a number.
- A learned text must not be almost the same as a phrase of a different tool in one of the modes.
- A phrase of the app always has priority.
- The app does not keep the sound. The log has only the number of words.

A change of the model for one user (LoRA) is not possible on the headset, because ONNX Runtime only runs the model there. It needs the training tools of icefall on a PC and recordings of the user.

`model/commands.txt` has the initial command list. In the app, the VR interface replaces it with the list in `app/vr/actions.gd`.
A new name can use all words after "set" or "new variable", for example "set antenna to forty". The words in `nameWords()` in `src/phrases.cpp` are the most reliable.

## Build

1. Run `./get_model.sh`. It downloads the model and examines the SHA-256 values.
2. Run `./build.sh host` for tests on a PC.
3. Set `ANDROID_NDK` to the NDK folder. Run `./build.sh arm64` for the headset.

The export must include `*.onnx` and `voice/model/*.txt`. The app must have the permission `RECORD_AUDIO`, and `audio/driver/enable_input` must be true.

## Tests

- `test_phrases` examines the text rules without sound.
- `test_meaning model ../../scripts/meaning/test.txt` counts the correct tools for the test sentences.
- `app/tests/voice_fields_test.gd` examines which number of the app a spoken number changes. It uses no sound.
- `test_audio <model> <mode> <variables> <wav>...` shows the result for WAV files (mono, 16 bit).
- `test/voice_test.gd` sends WAV files through the full Godot module.

Results on 2026-12-31. The sound came from text to speech, with added noise. There was no test with a person or on a Quest 2.

| Test | Noise | Correct | Refused | Incorrect |
|---|---|---|---|---|
| Numbers, names and commands, clear voices (Kokoro), 132 clips | low | 129 | 2 | 1 |
| Numbers, names and commands, clear voices (Kokoro), 132 clips | high | 125 | 2 | 5 |
| Numbers, names and commands, unclear voices (VCTK, LibriTTS), 176 clips | low | 124 | 39 | 13 |
| Commands with one or two sizes, clear voices, 48 clips | low | 46 | 2 | 0 |
| New variable names in commands, clear voices, 36 clips | low | 34 | 0 | 2 |
| Values in inches, clear voices, 50 clips | low | 50 | 0 | 0 |
| Values in inches, clear voices, 50 clips | high | 48 | 0 | 2 |
| Commands with sizes in inches, clear voices, 24 clips | low | 23 | 1 | 0 |
| First phrases of the VR interface, in a part, clear voices, 262 clips | low | 251 | 10 | 1 |
| First phrases of the VR interface, in a sketch, clear voices, 262 clips | low | 251 | 10 | 1 |
| Phrases of the newer tools, in a part, clear voices, 198 clips | low | 196 | 1 | 1 |
| Phrases of the newer tools, in a sketch, clear voices, 186 clips | low | 184 | 1 | 1 |
| Phrases in the scan mode, clear voices, 194 clips | low | 184 | 9 | 1 |

We adjusted the limits in `src/understand.cpp` with the same phrases. Thus the results for a person can be worse.
For the phrases of the VR interface, the command list was the full list of the app: 236 phrases in a part, 230 in a sketch and 108 in the scan mode.
These words were the most difficult: "accept", "arc", "cut", "delete", "finish", "front", "loft", "stop", "sweep" and "torus".
With high noise, "five sixteenths" can become "five sixteen" (516). Thus "five sixteenths of an inch" is a better text.
A phrase with two words or more is usually better than a short word. Prefer long phrases when you add a command.

There is no test with sound for the modes `value` and `size`. Only the text rules have a test.

One thread of a 2.1 GHz Xeon processor uses 0.02 seconds for each second of speech. On the headset, the module writes the time of each answer to the log of the app. It does not write the spoken words.

In the first log from a Quest 2 (version 0.12.0), an answer needed 114 to 163 ms for 1.6 to 3.1 seconds of sound. The first answer after the start needed 319 ms. The library then made its word lists after the words. Now it makes them while there is no request. The log cannot show if the words were correct.

## Model selection

| Model | Decision |
|---|---|
| zipformer-small-en-2023-06-26 (28 MB, Apache-2.0) | Selected |
| zipformer-en-2023-06-26, libriheavy medium and small (70 MB) | Not better in our tests |
| streaming-zipformer-en-20M | Lost the first words of short phrases |
| moonshine-tiny, nemo-streaming 80 ms | Less accurate for short numbers, and larger |
| gigaspeech | More accurate, but its data terms do not permit commercial use |
| kroko | Its license is not free |

Meta speech recognition needs an internet connection on the Quest 2, so we do not use it.

## Licenses

- Our code: LGPL-2.1-or-later. We did not copy code from other speech projects.
- ONNX Runtime 1.28.2: MIT.
- Speech model: Apache-2.0, from the k2-fsa project. LibriSpeech data (CC BY 4.0).
