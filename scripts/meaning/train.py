#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Trains the meaning model for "Did you mean...?". See README.md."""
import argparse, hashlib, io, json, random, re, tarfile, time, urllib.request
from pathlib import Path
import numpy as np, onnx, onnxruntime, torch
import torch.nn.functional as F
from onnx import numpy_helper
from onnxruntime.quantization import QuantType, quantize_dynamic

HERE = Path(__file__).resolve().parent
URL = "https://chroma-onnx-models.s3.amazonaws.com/all-MiniLM-L6-v2/onnx.tar.gz"
SHA256 = "913d7300ceae3b2dbc2c50d1de4baacab4be7b9380491c27fab7418616a16ec3"
LONG = 24          # Largest number of word parts in a sentence
SHARP = 20.0       # Scale of the similarity in the loss
BEGIN = ["i want to", "i would like to", "can you", "please", "let us", "now", "okay", "how do i", "i need to", "could you", "uh", "the", "just"]
END = ["please", "now", "here", "for me", "again", "this", "it"]


def base(folder):
    """Downloads all-MiniLM-L6-v2 (Apache-2.0) and examines the SHA-256 value."""
    if not (folder / "onnx/model.onnx").exists():
        data = urllib.request.urlopen(URL).read()
        if hashlib.sha256(data).hexdigest() != SHA256:
            raise SystemExit("The downloaded model is not the correct file.")
        with tarfile.open(fileobj=io.BytesIO(data)) as t:
            t.extractall(folder, filter="data")
    return onnx.load(folder / "onnx/model.onnx"), {w: i for i, w in enumerate((folder / "onnx/vocab.txt").read_text().split("\n"))}


def numbers(text, words):
    """Changes a sentence to word parts (WordPiece). The sentences have only the letters a to z and spaces."""
    out = [words["[CLS]"]]
    for w in re.findall("[a-z]+|[0-9]+", text.lower()):
        parts, i = [], 0
        while i < len(w):
            n = next((n for n in range(len(w), i, -1) if ("##" if i else "") + w[i:n] in words), 0)
            if not n:
                parts = [words["[UNK]"]]
                break
            parts.append(words[("##" if i else "") + w[i:n]])
            i = n
        out += parts
    return out[:LONG - 1] + [words["[SEP]"]]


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
    """BERT with the weights of the ONNX file. The names stay, so the trained weights go back into the same file."""
    def __init__(self, graph):
        super().__init__()
        values = {i.name: torch.tensor(numpy_helper.to_array(i)) for i in graph.initializer}
        self.source = {}                     # Our name -> (name in the file, transposed)
        for n in graph.node:
            if n.op_type == "MatMul" and n.input[1] in values:
                self.source[re.sub(r"/MatMul$", "", n.name).strip("/").replace("/", ".") + ".weight"] = (n.input[1], True)
        for k, v in values.items():
            if v.is_floating_point() and re.match(r"(embeddings|encoder)\.", k):
                self.source[k] = (k, False)
        self.w = torch.nn.ParameterDict({k.replace(".", "_"): torch.nn.Parameter(values[n].T.clone() if t else values[n].clone()) for k, (n, t) in self.source.items()})

    def part(self, name):
        return self.w[(name + ".weight").replace(".", "_")], self.w[(name + ".bias").replace(".", "_")]

    def forward(self, ids, mask, drop=0.0):
        d = lambda x: F.dropout(x, drop, self.training)
        norm = lambda x, n: F.layer_norm(x, (384,), *self.part(n), eps=1e-12)
        w = self.w
        x = w["embeddings_word_embeddings_weight"][ids] + w["embeddings_position_embeddings_weight"][:ids.shape[1]] + w["embeddings_token_type_embeddings_weight"][0]
        x = d(norm(x, "embeddings.LayerNorm"))
        for i in range(6):
            p = f"encoder.layer.{i}."
            q, k, v = (F.linear(x, *self.part(p + "attention.self." + n)).unflatten(-1, (12, 32)).transpose(1, 2) for n in ("query", "key", "value"))
            a = F.scaled_dot_product_attention(q, k, v, attn_mask=mask[:, None, None].bool()).transpose(1, 2).flatten(2)
            x = norm(x + d(F.linear(a, *self.part(p + "attention.output.dense"))), p + "attention.output.LayerNorm")
            h = F.linear(F.gelu(F.linear(x, *self.part(p + "intermediate.dense"))), *self.part(p + "output.dense"))
            x = norm(x + d(h), p + "output.LayerNorm")
        m = mask[..., None].to(x.dtype)
        return F.normalize((x * m).sum(1) / m.sum(1), dim=-1)

    def store(self, model, path):
        new = {n: (v.T if t else v).detach().cpu().contiguous().numpy() for (n, t), v in ((self.source[k], self.w[k.replace(".", "_")]) for k in self.source)}
        for i in model.graph.initializer:
            if i.name in new:
                i.CopyFrom(numpy_helper.from_array(new[i.name], i.name))
        onnx.save(model, path)


def change(text, rnd):
    """Makes a sentence different, as a user says it or as the speech model hears it."""
    w = text.split()
    if len(w) > 3 and rnd.random() < 0.15:
        w.pop(rnd.randrange(len(w)))
    if rnd.random() < 0.2:
        i = rnd.randrange(len(w))
        if len(w[i]) > 3:
            j = rnd.randrange(1, len(w[i]))
            w[i] = w[i][:j] + rnd.choice(["", " ", rnd.choice("aeiou"), rnd.choice("dtmnrl")]) + w[i][j + rnd.randrange(2):]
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
    nothing = []
    for mode, tools in known.items():
        names = [(t, s) for t, l in tools.items() for s in l]
        of = {t: [i for i, n in enumerate(names) if n[0] == t] for t in tools}
        e = embed([s for _, s in names])
        ask = [(t, s) for t, l in tests.get(mode, {}).items() for s in l]
        first = three = 0
        right, wrong = [], []
        for (t, s), v in zip(ask, embed([s for _, s in ask]) if ask else []):
            r = score(v, e, of)
            best = sorted(r, key=r.get, reverse=True)[:3]
            first += best[0] == t
            three += t in best
            (right if best[0] == t else wrong).append(r[best[0]])
            if show and best[0] != t:
                print(f"  {s} ({t}): {', '.join(best)}")
        if ask:
            print(f"{mode}: first {first}, in three {three}, of {len(ask)}. Lowest value of 90 % of the correct ones: {np.quantile(right, 0.1) if right else 0:.2f}")
        no = tests.get("none", {}).get("none", [])
        if no:
            n = [max(score(v, e, of).values()) for v in embed(no)]
            print(f"  not a command: {len(no)}, 90 % are below {np.quantile(n, 0.9):.2f}, highest {max(n):.2f}")


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument("--out", type=Path, default=Path("meaning"))
    a.add_argument("--epochs", type=int, default=10)
    a.add_argument("--rate", type=float, default=5e-5)
    a.add_argument("--seed", type=int, default=1)
    a.add_argument("--check", action="store_true", help="keep 1 of 8 sentences out of the training, and test with them only")
    o = a.parse_args()
    o.out.mkdir(parents=True, exist_ok=True)
    rnd = random.Random(o.seed)
    torch.manual_seed(o.seed)
    device = "cuda" if torch.cuda.is_available() else "cpu"
    file, words = base(o.out)
    model = Model(file.graph).to(device)

    train, test = sentences(HERE / "train.txt"), sentences(HERE / "test.txt")
    none = train.pop("none")["none"]
    same = {t: l[0][1:].strip() for m in train.values() for t, l in m.items() if l[0].startswith("=")}
    known = {m: {t: [] for t in l if t not in same} for m, l in train.items()}
    for mode, tools in json.loads((HERE / "tools.json").read_text()).items():
        for t, d in tools.items():
            if same.get(t, t) not in known[mode]:
                raise SystemExit(f"Tool {t} has no sentences in train.txt.")
            known[mode][same.get(t, t)] += d["phrases"] + ([d["about"].lower().replace(".", "").replace(",", "")] if d["about"] else [])
    if o.check:
        test = {m: {} for m in known}
    for m, tools in known.items():
        for t in tools:
            l = train[m][t]
            if o.check:
                k = [s for s in l if hashlib.md5((s + str(o.seed)).encode()).digest()[0] < 32 and s not in tools[t]]
                test[m][t], l = k, [s for s in l if s not in k]
            tools[t] = list(dict.fromkeys(tools[t] + l))
    for m in known:
        used = {s for l in known[m].values() for s in l} & {s for l in test[m].values() for s in l}
        if used:
            raise SystemExit(f"These test sentences are also in the training: {used}")

    def batch(texts):
        e = [numbers(t, words) for t in texts]
        n = max(map(len, e))
        ids = torch.tensor([x + [0] * (n - len(x)) for x in e], device=device)
        return ids, (ids != 0).long()

    def embed(texts):
        model.eval()
        with torch.no_grad():
            return np.concatenate([model(*batch(texts[i:i + 256])).float().cpu().numpy() for i in range(0, len(texts), 256)])

    print("Device:", device, "\nBefore the training")
    examine(embed, known, test)
    best = torch.optim.AdamW(model.parameters(), lr=o.rate, weight_decay=0.01)
    size = 64
    steps = [(m, sum(len(l) for l in t.values()) // size + 1) for m, t in known.items()]
    total, done, begin = o.epochs * sum(n for _, n in steps), 0, time.time()
    for epoch in range(o.epochs):
        model.train()
        order = [m for m, n in steps for _ in range(n)]
        rnd.shuffle(order)
        loss_sum = 0.0
        for m in order:
            # Each tool in the batch has two sentences. They must be nearer to each other than to all other sentences.
            tools = rnd.sample(list(known[m]), min(size, len(known[m])))
            pairs = [rnd.sample(known[m][t], 2) for t in tools]
            v = model(*batch([change(p[0], rnd) for p in pairs] + [p[1] for p in pairs] + [change(s, rnd) for s in rnd.sample(none, 16)]), drop=0.1)
            n = len(tools)
            x, y, z = v[:n], v[n:2 * n], v[2 * n:]
            goal = torch.arange(n, device=device)
            loss = (F.cross_entropy(SHARP * x @ torch.cat([y, z]).T, goal) + F.cross_entropy(SHARP * y @ torch.cat([x, z]).T, goal)) / 2
            loss = loss + F.relu(z @ y.T - 0.2).mean()
            for g in best.param_groups:
                g["lr"] = o.rate * min(1.0, (done + 1) / (0.1 * total)) * (1.0 - done / total)
            best.zero_grad()
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            best.step()
            done += 1
            loss_sum += loss.item()
        print(f"Part {epoch + 1} of {o.epochs}: loss {loss_sum / len(order):.3f}, {time.time() - begin:.0f} s", flush=True)
        if o.check and (epoch + 1) % 5 == 0:
            examine(embed, known, test)
    if o.check:
        return
    print("After the training")
    examine(embed, known, test)

    model.store(file, o.out / "full.onnx")
    quantize_dynamic(o.out / "full.onnx", o.out / "meaning.onnx", weight_type=QuantType.QInt8)
    s = onnxruntime.InferenceSession(str(o.out / "meaning.onnx"))

    def small(texts):   # One sentence at a time, as in the app
        out = []
        for t in texts:
            e = np.array([numbers(t, words)])
            h = s.run(None, {"input_ids": e, "attention_mask": np.ones_like(e), "token_type_ids": np.zeros_like(e)})[0][0].mean(0)
            out.append(h / np.linalg.norm(h))
        return np.array(out)

    print("The small file for the app")
    examine(small, known, test, show=True)
    (o.out / "sentences.json").write_text(json.dumps({"tools": known, "same": same}, indent=1))
    print("Result:", o.out / "meaning.onnx", f"({(o.out / 'meaning.onnx').stat().st_size / 1e6:.1f} MB)")


if __name__ == "__main__":
    main()
