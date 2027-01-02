# Meaning model

This folder makes the model that finds a tool for a phrase that the app does not know. An example is "round off the edge" for "Fillet".

| File | Function |
|---|---|
| `train.txt` | Sentences for each tool, and sentences that are not commands |
| `test.txt` | Sentences for the test. They must not be in `train.txt`. |
| `tools.json` | The spoken phrases and the descriptions of the tools. `tools.gd` writes it from the app. |
| `train.py` | Downloads the word vectors, trains them, shows the test, and writes the two files of the app |

The model has 20,000 words with 128 numbers for each word. A sentence is the sum of its words. Sentences with almost the same meaning have almost the same direction. The model does not know the sequence of the words.

The word vectors come from fastText (`wiki-news-300d-1M`, CC BY-SA 3.0). Thus `app/voice/model/meaning.bin` also has the license CC BY-SA 3.0.

## Train

```
python3 -m venv v && v/bin/pip install torch numpy
v/bin/python scripts/meaning/train.py
```

The download has 680 MB. The training needs 10 seconds on a PC without a graphics processor. The script writes `meaning.bin` and `meaning.txt` in `app/voice/model/`.

After a change of the sentences, use `--check` first. It keeps some sentences of `train.txt` out of the training, and uses only them for the test.

## Add a tool

1. Add six sentences or more to `train.txt`. The script stops if a tool has no sentences.
2. Add one sentence or more to `test.txt`.
3. Write `tools.json` again. The command is in `tools.gd`.
4. Train the model.

Without these steps, the app compares only the words for a new tool.

## Results

2027-01-02, with the 131 commands in `test.txt`:

| Method | Correct tool first | Correct tool in the first three |
|---|---|---|
| Comparison of words | 42 | 58 |
| This model | 92 | 115 |
| all-MiniLM-L6-v2 after the same training (23 MB). Its training data has an unclear license. | 110 | 126 |

The same author wrote `train.txt` and `test.txt`. Thus the results with real users can be lower.

For 90 % of the correct tools, the similarity is more than 0.70. For sentences that are not commands, the middle value is 0.51, and the highest is 0.76. The app uses 0.6 as the limit.
