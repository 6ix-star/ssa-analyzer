// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
// libKeyFinder on raw f32 mono 44.1 kHz from stdin; prints the key index (0 = A major ... 23 = Ab minor, 24 = silence).
#include <keyfinder/keyfinder.h>
#include <cstdio>
#include <vector>
int main() {
    std::vector<float> x;
    float buf[65536];
    size_t got;
    while ((got = fread(buf, sizeof(float), 65536, stdin)) > 0) x.insert(x.end(), buf, buf + got);
    KeyFinder::AudioData a;
    a.setFrameRate(44100);
    a.setChannels(1);
    a.addToSampleCount((unsigned int)x.size());
    for (size_t i = 0; i < x.size(); ++i) a.setSample((unsigned int)i, x[i]);
    KeyFinder::KeyFinder k;
    printf("%d\n", (int)k.keyOfAudio(a));
    return 0;
}
