#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Trains the meaning model for "Did you mean...?". See README.md."""
import argparse, hashlib, json, random, re, time, urllib.request, zipfile
from pathlib import Path
import numpy as np, torch
import torch.nn.functional as F

HERE = Path(__file__).resolve().parent
URL = "https://dl.fbaipublicfiles.com/fasttext/vectors-english/wiki-news-300d-1M.vec.zip"
SHA256 = "bdeb85f44892c505953e3654183e9cb0d792ee51be0992460593e27198d746f8"
WORDS = 20000      # The most frequent words. The words of the tools are always in the model.
SIZE = 128         # Numbers for one word
SHARP = 20.0       # Scale of the similarity in the loss
BEGIN = ["i want to", "i would like to", "can you", "please", "let us", "now", "okay", "how do i", "i need to", "could you", "uh", "the", "just"]
END = ["please", "now", "here", "for me", "again", "this", "it"]


def split(text):
    return re.findall("[a-z]+", text.lower())


def base(folder, need):
    """Downloads the word vectors (CC BY-SA 3.0), examines the SHA-256 value, and reads the necessary words."""
    path = folder / "words.zip"
    if not path.exists():
        urllib.request.urlretrieve(URL, folder / "words.tmp")
        (folder / "words.tmp").rename(path)
    with path.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != SHA256:
            raise SystemExit("The downloaded file is not correct.")
    words, vectors = {}, []
    with zipfile.ZipFile(path) as z, z.open(z.namelist()[0]) as f:
        f.readline()
        for line in f:
            w, _, rest = line.decode().partition(" ")
            if (len(words) < WORDS or w in need) and re.fullmatch("[a-z]+", w) and w not in words:
                words[w] = len(words)
                vectors.append(np.array(rest.split(), dtype=np.float32))
    return words, np.array(vectors)


def sentences(path):
    out, mode = {}, None
    for line in path.read_text().splitlines():
        if line.startswith("["):
            mode = out.setdefault(line[1:-1], {})
        elif line and not line.startswith("#"):
            tool, text = line.split(":", 1)
            mode[tool] = [s.strip() for s in text.split(";")]
    return out


class Model(torch.nn.Module):
    """A sentence is the sum of its words. The training changes the words, their weights, and the 128 directions."""
    def __init__(self, words, vectors):
        super().__init__()
        self.words = words
        v = vectors - vectors.mean(0)
        v /= np.linalg.norm(v, axis=1, keepdims=True)
        self.start = torch.nn.Buffer(torch.tensor(v))
        self.move = torch.nn.Parameter(torch.zeros_like(self.start))
        # A frequent word, such as "the", tells less.
        self.weight = torch.nn.Parameter(-0.5 * (6 - torch.log1p(torch.arange(len(v)).float())).clamp(min=0))
        self.turn = torch.nn.Parameter(torch.tensor(np.linalg.svd(v, full_matrices=False)[2][:SIZE].T.copy()))

    def rows(self, i):
        return ((self.start[i] + self.move[i]) * self.weight[i].exp()[:, None]) @ self.turn

    def forward(self, texts):
        ids = [[self.words[w] for w in split(t) if w in self.words] for t in texts]
        to = lambda x: torch.tensor(x, dtype=torch.long, device=self.move.device)
        sums = torch.zeros(len(ids), SIZE, device=self.move.device)
        return F.normalize(sums.index_add(0, to([n for n, x in enumerate(ids) for _ in x]), self.rows(to(sum(ids, [])))), dim=-1)


def change(text, rnd):
    """Makes a sentence different, as a user says it."""
    w = text.split()
    if len(w) > 3 and rnd.random() < 0.15:
        w.pop(rnd.randrange(len(w)))
    if rnd.random() < 0.3:
        w = [rnd.choice(BEGIN)] + w
    if rnd.random() < 0.15:
        w += [rnd.choice(END)]
    return " ".join(w)


def score(said, tools, of):
    """Value of each tool for one sentence: the mean of its two nearest sentences."""
    s = tools @ said
    return {t: float(np.sort(s[i])[-2:].mean()) for t, i in of.items()}


def examine(embed, known, tests, show=False):
    """Counts the sentences with the correct tool first and in the first three."""
    for mode, tools in known.items():
        names = [(t, s) for t, l in tools.items() for s in l]
        of = {t: [i for i, n in enumerate(names) if n[0] == t] for t in tools}
        e = embed([s for _, s in names])
        ask = [(t, s) for t, l in tests.get(mode, {}).items() for s in l]
        first = three = 0
        right = []
        for (t, s), v in zip(ask, embed([s for _, s in ask])):
            r = score(v, e, of)
            best = sorted(r, key=r.get, reverse=True)[:3]
            first += best[0] == t
            three += t in best
            if t in best:
                right.append(r[t])
            elif show:
                print(f"  {s} ({t}): {', '.join(best)}")
        print(f"{mode}: first {first}, in three {three}, of {len(ask)}. 90 % of the correct ones have more than {np.quantile(right, 0.1):.2f}.")
        no = tests.get("none", {}).get("none", [])
        if no:
            n = [max(score(v, e, of).values()) for v in embed(no)]
            print(f"  {len(no)} sentences that are not commands: middle {np.median(n):.2f}, highest {max(n):.2f}")


def small(m):
    """8-bit numbers with one scale for each row"""
    scale = np.abs(m).max(1).clip(1e-9) / 127
    return np.round(m / scale[:, None]).astype(np.int8), scale.astype("<f4")


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument("--work", type=Path, default=Path("build/meaning"), help="folder for the download")
    a.add_argument("--out", type=Path, default=HERE.parent.parent / "app/voice/model")
    a.add_argument("--epochs", type=int, default=8)
    a.add_argument("--rate", type=float, default=3e-3)
    a.add_argument("--seed", type=int, default=1)
    a.add_argument("--check", action="store_true", help="keep 1 of 8 sentences out of the training, test with them only, and write no files")
    o = a.parse_args()
    o.work.mkdir(parents=True, exist_ok=True)
    rnd = random.Random(o.seed)
    torch.manual_seed(o.seed)
    device = "cuda" if torch.cuda.is_available() else "cpu"

    train, test = sentences(HERE / "train.txt"), sentences(HERE / "test.txt")
    none = train.pop("none")["none"]
    same = {t: l[0][1:].strip() for m in train.values() for t, l in m.items() if l[0].startswith("=")}
    known = {m: {t: [] for t in l if t not in same} for m, l in train.items()}
    for mode, tools in json.loads((HERE / "tools.json").read_text()).items():
        for t, d in tools.items():
            if same.get(t, t) not in known[mode]:
                raise SystemExit(f"Tool {t} has no sentences in train.txt.")
            known[mode][same.get(t, t)] += d["phrases"] + ([" ".join(split(d["about"]))] if d["about"] else [])
    need = {w for m, l in known.items() for t in l for s in l[t] + train[m][t] for w in split(s)}
    words, vectors = base(o.work, need)
    print("Words that the model does not know:", sorted(need - set(words)))
    if o.check:
        test = {m: {} for m in known}
    for m, tools in known.items():
        for t in tools:
            l = train[m][t]
            if o.check:
                k = [s for s in l if hashlib.md5((s + str(o.seed)).encode()).digest()[0] < 32 and s not in tools[t]]
                test[m][t], l = k, [s for s in l if s not in k]
            tools[t] = list(dict.fromkeys(tools[t] + l))
        used = {s for l in tools.values() for s in l} & {s for l in test[m].values() for s in l}
        if used:
            raise SystemExit(f"These test sentences are also in the training: {used}")

    model = Model(words, vectors).to(device)

    def embed(texts):
        with torch.no_grad():
            return model(texts).cpu().numpy()

    print("Device:", device, "\nBefore the training")
    examine(embed, known, test)
    rates = [o.rate, o.rate * 10, o.rate * 0.3]
    best = torch.optim.Adam([{"params": [p]} for p in (model.move, model.weight, model.turn)])
    size = 64
    steps = [(m, sum(len(l) for l in t.values()) // size + 1) for m, t in known.items()]
    total, done, begin = o.epochs * sum(n for _, n in steps), 0, time.time()
    for epoch in range(o.epochs):
        order = [m for m, n in steps for _ in range(n)]
        rnd.shuffle(order)
        loss_sum = 0.0
        for m in order:
            # Each tool has two sentences. They must be nearer to each other than to all other sentences.
            tools = rnd.sample(list(known[m]), min(size, len(known[m])))
            pairs = [rnd.sample(known[m][t], 2) for t in tools]
            x, y, z = model([change(p[0], rnd) for p in pairs] + [p[1] for p in pairs] + rnd.sample(none, 16)).split([len(tools), len(tools), 16])
            goal = torch.arange(len(tools), device=device)
            loss = (F.cross_entropy(SHARP * x @ torch.cat([y, z]).T, goal) + F.cross_entropy(SHARP * y @ torch.cat([x, z]).T, goal)) / 2
            loss = loss + F.relu(z @ y.T - 0.2).mean()
            for g, r in zip(best.param_groups, rates):
                g["lr"] = r * (1.0 - done / total)
            best.zero_grad()
            loss.backward()
            best.step()
            done += 1
            loss_sum += loss.item()
        print(f"Part {epoch + 1} of {o.epochs}: loss {loss_sum / len(order):.3f}, {time.time() - begin:.0f} s", flush=True)
    print("After the training")
    examine(embed, known, test, show=True)
    if o.check:
        return

    with torch.no_grad():
        table, scale = small(model.rows(torch.arange(len(words), device=device)).cpu().numpy())
    lines = [(" ".join([t] + [a for a, b in same.items() if b == t]), s) for tools in known.values() for t, l in tools.items() for s in l]
    # Header (4 numbers), then the scales and the rows of the words, then the rows of the sentences
    data = np.array([0x314D434F, SIZE, len(words), len(lines)], "<i4").tobytes() + scale.tobytes() + table.tobytes() + small(embed([s for _, s in lines]))[0].tobytes()
    (o.out / "meaning.bin").write_bytes(data)
    # One word on each line, then one line with the tools for each sentence
    (o.out / "meaning.txt").write_text("".join(w + "\n" for w in words) + "".join(t + "\n" for t, _ in lines))
    print("Result:", o.out / "meaning.bin", f"({len(data) / 1e6:.1f} MB)")


if __name__ == "__main__":
    main()
