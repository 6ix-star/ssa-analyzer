# Other analyzers

The head-to-head in the main README: the same sets, labels and scoring as `bench/eval.py`, other tools run in Docker.

```sh
docker build -t mir-comp bench/others
# one tool on one set; writes $MIR_DATASETS/cache/comp/<set>.<tool>.json
docker run --rm -e MIR_DATASETS=/data -v $MIR_DATASETS:/data -v $PWD/bench:/bench:ro \
  -v $PWD/bench/others/comp.py:/opt/comp.py:ro mir-comp python comp.py madmom key 8
# the table, with McNemar's test against ours
MIR_DATASETS=... python bench/others/table.py
```

Tools: `madmom` (key CNN + `TempoEstimationProcessor`), `ess_key_<profile>` (Essentia `KeyExtractor`),
`ess_rhythm` (`RhythmExtractor2013`, multifeature), `ess_percival`, `keyfinder` (libKeyFinder, as in Mixxx),
`beatthis` (BPM from the median beat interval), `deeprhythm`. Sets: `key`, `hiphop`, `tempo`.
