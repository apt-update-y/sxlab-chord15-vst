// LFO tempo-sync check: the LFO phase must follow the host musical position.
//   g++ -O2 -std=c++17 -o tests/lfo_sync tests/lfo_sync.cpp -lm && ./tests/lfo_sync
#include <cstdio>
#include <cmath>
#include <vector>
#include "../dsp/chord15_core.h"

using namespace chord15;

static double measurePeriod (double bpm, float rateKnob, bool playing, bool hasPpq, int seconds = 8)
{
    Core core;
    core.prepare (48000.0);
    core.reset();

    Params p;
    p.drone = true;
    p.lfoSync = true;
    p.lfoRate[0] = rateKnob;   // LFO 1 -> COARSE
    p.lfoWf[0]   = 0.2f;       // triangle, audible amplitude

    const int blockSize = 256;
    const int n = seconds * 48000;
    double last = 0.0, firstCross = -1.0, lastCross = -1.0;
    int crossings = 0;

    for (int i = 0; i < n; ++i)
    {
        if (i % blockSize == 0)
            core.setTransport ((double) i / 48000.0 * bpm / 60.0 * (playing ? 1 : 0), bpm, playing, hasPpq);

        const float out = core.process (p);
        (void) out;

        const double v = (double) core.lfoValueAt (0);
        const double t = (double) i / 48000.0;

        // skip the first half second: the phase starts at 0, so the very first
        // rising crossing is not a full period
        if (last <= 0.0 && v > 0.0 && t > 0.5)
        {
            if (firstCross < 0.0) firstCross = t;
            else { lastCross = t; ++crossings; }
        }
        last = v;
    }

    if (crossings == 0) return -1.0;
    return (lastCross - firstCross) / (double) crossings;
}

int main()
{
    struct Case { double bpm; float rate; const char* name; double expect; };
    // knob value standing in the middle of a division step: (idx * 512 + 256) / 4095
    const Case cases[] = {
        { 120.0, 2304.0f / 4095.0f, "120 BPM, 1/4",   0.500 },
        {  90.0, 2304.0f / 4095.0f, " 90 BPM, 1/4",   0.667 },
        { 120.0, 2816.0f / 4095.0f, "120 BPM, 1/8",   0.250 },
        { 120.0, 1280.0f / 4095.0f, "120 BPM, 1 BAR", 2.000 },
    };

    int bad = 0;
    for (bool playing : { false, true })
    for (bool hasPpq : { false, true })
    for (const auto& c : cases)
    {
        const double period = measurePeriod (c.bpm, c.rate, playing, hasPpq);
        const double err = 100.0 * std::fabs (period - c.expect) / c.expect;
        std::printf ("%s  period=%.4f s  expect=%.3f s  err=%.2f%%\n",
                     c.name, period, c.expect, err);
        if (err > 1.5) ++bad;
    }

    std::printf (bad == 0 ? "SYNC OK\n" : "SYNC FAILED\n");
    return bad == 0 ? 0 : 1;
}
