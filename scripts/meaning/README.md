# Meaning model

This folder trains the model that finds a tool for a phrase that the app does not know. An example is "round off the edge" for "Fillet".

| File | Function |
|---|---|
| `train.txt` | Sentences for each tool, and sentences that are not commands |
| `test.txt` | Sentences for the test. They must not be in `train.txt`. |
| `tools.json` | The spoken phrases and the descriptions of the tools. `tools.gd` writes it from the app. |
| `train.py` | Downloads the initial model, trains it, makes the small file, and shows the test |

The initial model is all-MiniLM-L6-v2 (Apache-2.0, 23 million parameters). It changes a sentence to 384 numbers. Sentences with almost the same meaning get almost the same numbers.

## Train

```
python3 -m venv v && v/bin/pip install torch numpy onnx onnxruntime
v/bin/python scripts/meaning/train.py --out build/meaning
```

The script uses the graphics processor if there is one. Without it, four processor cores need three minutes.

The result is `build/meaning/meaning.onnx` (23 MB) with `sentences.json`.

After a change of the sentences, run the script with `--check` first. It keeps some sentences of `train.txt` out of the training and uses only them for the test.

## Add a tool

1. Add six sentences or more to `train.txt`. The script stops if a tool has no sentences.
2. Add one sentence or more to `test.txt`.
3. Write `tools.json` again. The command is in `tools.gd`.

## Results

2027-01-02, with the 131 commands in `test.txt`:

| Method | Correct tool first | Correct tool in the first three |
|---|---|---|
| Comparison of words (`app/vr/voice_guess.gd`) | 42 | 58 |
| Initial model with the sentences of `train.txt` | 96 | 121 |
| Trained model, small file | 110 | 126 |

The same author wrote the two files. Thus the results with real users can be lower.
