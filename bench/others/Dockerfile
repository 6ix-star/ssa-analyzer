# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
# The other analyzers, for the head-to-head in the README: madmom, Essentia, libKeyFinder, beat_this, DeepRhythm.
# Their licences (AGPL, GPL, CC BY-NC-SA weights) apply to them; nothing of theirs is in this repository.
FROM python:3.11-slim-bookworm
RUN apt-get update && apt-get install -y --no-install-recommends ffmpeg build-essential git pkg-config cmake libfftw3-dev \
    && rm -rf /var/lib/apt/lists/*
RUN git clone --depth 1 https://github.com/mixxxdj/libkeyfinder /tmp/kf && cmake -S /tmp/kf -B /tmp/kf/b -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release && cmake --build /tmp/kf/b -j8 && cmake --install /tmp/kf/b && ldconfig && rm -rf /tmp/kf
RUN pip install --no-cache-dir numpy==1.26.4 scipy cython mido
RUN pip install --no-cache-dir --no-build-isolation git+https://github.com/CPJKU/madmom
RUN pip install --no-cache-dir essentia
RUN pip install --no-cache-dir torch torchaudio --index-url https://download.pytorch.org/whl/cpu
RUN pip install --no-cache-dir beat-this deeprhythm soundfile soxr
COPY kf.cpp /opt/kf.cpp
RUN g++ -O2 /opt/kf.cpp -o /usr/local/bin/kf -I/usr/local/include -L/usr/local/lib -lkeyfinder -lfftw3
COPY comp.py /opt/comp.py
WORKDIR /opt
