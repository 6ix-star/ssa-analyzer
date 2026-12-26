# The tempo network, December 2026

The scripts as they were run: a record, not a one-command pipeline. They expect `MIR_DATASETS` and cached files.

| file | what it does |
|---|---|
| `prep.py`, `dump.py`, `split.py` | the training lists, the cached spectrograms, the five folds |
| `fingerprint.py` | looks for test audio inside the training audio; two tracks matched and were removed |
| `tempo_net.py`, `export_tempo.py` | trains the network, writes `src/temponet_weights.h` |
| `guard.py` | the rule for when the network may move the estimate |
| `finaltest.py` | the one run on the test sets |
| `charts.json` | every number with its confidence interval, tracks gained and lost, and the other tools |

**Trained on** GiantSteps MTG Key audio with Hendrik Schreiber's tempo labels
([Zenodo 3553592](https://zenodo.org/records/3553592), CC BY 4.0), Ballroom (ISMIR 2004, CPJKU annotations) and
GTZAN without its hip-hop genre. Chosen by five-fold cross-validation on those; GiantSteps Tempo and GTZAN hip-hop
were scored once, after the choice was made.

**Tried and dropped.** Gradient-boosted trees over the same candidates (no better in cross-validation, much worse on
a set left out), synthetic beats in the training mix (GTZAN 81.9 → 79.8), a larger network (worse on two sets).
A larger key network, distilled from four teachers, gained 2 points on GiantSteps Key (p = 0.13) and lost one on
hip-hop, so the key weights did not change.
