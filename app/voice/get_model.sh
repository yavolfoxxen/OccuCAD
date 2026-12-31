#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Downloads the speech model from its official release and examines the SHA-256 values.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
name=sherpa-onnx-zipformer-small-en-2023-06-26
url=https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/$name.tar.bz2
sums="$here/model/SHA256SUMS"
if (cd "$here/model" && sha256sum --check --quiet "$sums") 2>/dev/null; then echo "The model is ready."; exit 0; fi
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
curl -fL --retry 3 -o "$tmp/model.tar.bz2" "$url"
tar xjf "$tmp/model.tar.bz2" -C "$tmp" --no-same-owner
for part in encoder decoder joiner; do cp "$tmp/$name/$part-epoch-99-avg-1.int8.onnx" "$here/model/$part.onnx"; done
cp "$tmp/$name/tokens.txt" "$here/model/tokens.txt"
(cd "$here/model" && sha256sum --check "$sums")
