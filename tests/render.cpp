// Offline harness for chord15_core.h -- no JUCE, plain g++.
// Renders factory presets and test scenes to WAV, prints measurements.
//
//   g++ -O2 -std=c++17 -o tests/render tests/render.cpp -lm && ./tests/render
//
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
#include <functional>
#include <algorithm>

#include "../dsp/chord15_core.h"

using namespace chord15;

static const double SR = 48000.0;

// ------------------------------------------------------------------ WAV out
static void writeWav (const std::string& path, const std::vector<float>& x, double sr)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) { std::printf ("cannot write %s\n", path.c_str()); return; }

    const uint32_t n = (uint32_t) x.size();
    const uint32_t dataBytes = n * 2;
    const uint32_t chunk = 36 + dataBytes;

    auto u32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };

    std::fwrite ("RIFF", 1, 4, f); u32 (chunk); std::fwrite ("WAVE", 1, 4, f);
    std::fwrite ("fmt ", 1, 4, f); u32 (16); u16 (1); u16 (1);
    u32 ((uint32_t) sr); u32 ((uint32_t) sr * 2); u16 (2); u16 (16);
    std::fwrite ("data", 1, 4, f); u32 (dataBytes);

    for (uint32_t i = 0; i < n; ++i)
    {
        float v = x[i];
        if (v >  1.0f) v =  1.0f;
        if (v < -1.0f) v = -1.0f;
        int32_t s = (int32_t) std::lround (v * 32767.0f);
        u16 ((uint16_t) (int16_t) s);
    }
    std::fclose (f);
}

// ------------------------------------------------------------- measurements
struct Metrics { double peakDb, rmsDb, dc, f0, maxStep; };

static Metrics measure (const std::vector<float>& x)
{
    Metrics m { -160, -160, 0, 0, 0 };
    if (x.empty()) return m;

    double peak = 0, sum = 0, dc = 0;
    for (float v : x) { peak = std::max (peak, (double) std::fabs (v)); dc += v; }
    dc /= (double) x.size();
    for (float v : x) sum += (double) v * v;
    m.peakDb = 20.0 * std::log10 (std::max (peak, 1e-9));
    m.rmsDb  = 20.0 * std::log10 (std::max (std::sqrt (sum / (double) x.size()), 1e-9));
    m.dc = dc;

    for (size_t i = 1; i < x.size(); ++i)
        m.maxStep = std::max (m.maxStep, (double) std::fabs (x[i] - x[i - 1]));

    // pitch: autocorrelation on an 8192-sample window from the middle
    const size_t win = 8192;
    if (x.size() > win + 4096)
    {
        const size_t off = x.size() / 2 - win / 2;
        std::vector<double> w (win);
        double mean = 0;
        for (size_t i = 0; i < win; ++i) { w[i] = x[off + i]; mean += w[i]; }
        mean /= (double) win;
        for (size_t i = 0; i < win; ++i) w[i] -= mean;

        const int minLag = (int) (SR / 1200.0), maxLag = (int) (SR / 20.0);
        std::vector<double> correlation (maxLag + 1);
        double best = 0.0;
        int bestLag = 0;
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double s = 0;
            for (size_t i = 0; i + lag < win; ++i) s += w[i] * w[i + lag];
            s /= (double) (win - lag);
            correlation[lag] = s;
            if (s > best) { best = s; bestLag = lag; }
        }
        // Repeated periods produce similar peaks. Prefer the earliest
        // strong local maximum to avoid reporting a subharmonic.
        for (int lag = minLag + 1; lag < bestLag; ++lag)
        {
            const double peak = correlation[lag];
            if (peak >= 0.95 * best && peak >= correlation[lag - 1]
                                    && peak > correlation[lag + 1])
            {
                bestLag = lag;
                break;
            }
        }
        if (bestLag > 0) m.f0 = SR / (double) bestLag;
    }
    return m;
}

// ---------------------------------------------------------- factory presets
// 48 bytes each, verbatim from FW-Main/Src/main.c (eeprom_defaults)
struct Factory { const char* name; const uint8_t b[48]; };

static const Factory kFactory[] = {
    { "M1", { 197,8, 72,8, 149,9, 120,7, 17,14, 102,10,
              255,7, 255,7, 255,7, 255,7, 255,7, 255,7,
              166,4, 12,7, 18,9, 79,4, 164,4, 104,6,
              1,0, 0,0, 8,0, 0,0, 52,0, 0,32 } },
    { "M2", { 165,8, 72,8, 212,9, 75,4, 0,0, 104,7,
              255,7, 255,7, 104,6, 179,10, 255,7, 255,7,
              255,7, 255,7, 255,7, 255,7, 255,7, 255,7,
              1,0, 0,0, 4,0, 0,0, 52,0, 0,32 } },
    { "M3", { 134,7, 65,8, 186,8, 222,2, 117,6, 120,8,
              0,0, 255,15, 255,15, 255,15, 110,7, 113,4,
              255,15, 143,8, 255,15, 255,7, 66,11, 255,7,
              1,0, 0,0, 2,0, 0,0, 52,0, 0,32 } },
};

static uint16_t le16 (const uint8_t* p) { return (uint16_t) (p[0] | (p[1] << 8)); }

static Params loadFactory (const Factory& f, int engine)
{
    Params p;
    p.fine   = le16 (f.b + 0)  / 4095.0f;
    p.coarse = le16 (f.b + 2)  / 4095.0f;
    p.unison = le16 (f.b + 4)  / 4095.0f;
    p.shape  = le16 (f.b + 6)  / 4095.0f;
    p.chord  = le16 (f.b + 8)  / 4095.0f;
    p.spread = le16 (f.b + 10) / 4095.0f;

    for (int i = 0; i < 6; ++i)
    {
        const uint16_t wf   = le16 (f.b + 12 + i * 4);
        const uint16_t rate = le16 (f.b + 12 + i * 4 + 2);
        p.lfoWf[i]   = wf   / 4095.0f;
        p.lfoRate[i] = rate / 4095.0f;
    }

    p.drone  = f.b[36] != 0;
    p.engine = engine;
    return p;
}

// ------------------------------------------------------------------ helpers
static void trimFade (std::vector<float>& x, double sr)
{
    const size_t fadeN = (size_t) (0.02 * sr);
    if (x.size() > fadeN)
        for (size_t i = 0; i < fadeN; ++i)
            x[x.size() - fadeN + i] *= 1.0f - (float) i / (float) fadeN;
}

struct Scene
{
    std::string name;
    Params base;
    double seconds = 8.0;
    std::function<void (Core&, Params&, double t)> script;
};

static Metrics renderScene (const Scene& sc, const std::string& dir)
{
    Core core;
    core.prepare (SR);
    core.reset();

    Params p = sc.base;
    const int n = (int) (sc.seconds * SR);
    std::vector<float> buf;
    buf.reserve ((size_t) n);

    for (int i = 0; i < n; ++i)
    {
        const double t = (double) i / SR;
        if (sc.script) sc.script (core, p, t);
        buf.push_back (core.process (p));
    }

    trimFade (buf, SR);
    const Metrics m = measure (buf);
    writeWav (dir + "/" + sc.name + ".wav", buf, SR);

    std::printf ("%-24s f0=%8.2f Hz  peak=%6.1f dB  rms=%6.1f dB  dc=%+0.4f  maxStep=%.3f\n",
                 sc.name.c_str(), m.f0, m.peakDb, m.rmsDb, m.dc, m.maxStep);
    return m;
}

// --------------------------------------------------------- note helper
struct NoteEv { double at; int note; int vel; };

static void playNotes (Core& c, double t, const std::vector<NoteEv>& ev, int& idx)
{
    while (idx < (int) ev.size() && ev[(size_t) idx].at <= t)
    {
        const NoteEv& e = ev[(size_t) idx];
        if (e.vel == 0) c.noteOff (e.note);
        else            c.noteOn (e.note, e.vel);
        ++idx;
    }
}


int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "out";
    std::string mk = "mkdir -p " + dir;
    if (std::system (mk.c_str()) != 0) { std::printf ("mkdir failed\n"); return 1; }

    std::vector<Scene> scenes;

    // 1. factory presets, drone on, default note 57 (A3)
    for (const Factory& f : kFactory)
    {
        Scene s;
        s.name = std::string ("factory_") + f.name;
        s.base = loadFactory (f, 0);
        s.seconds = 8.0;
        s.script = [] (Core& c, Params&, double t) {
            if (t < 2.0 / SR) c.noteOn (57, 110);
        };
        scenes.push_back (s);
    }

    // 2. calibration: single oscillator path -> known pitch
    {
        Scene s;
        s.name = "cal_A3";
        s.base.fine = 0.5f; s.base.coarse = 0.5f; s.base.unison = 0.0f;
        s.base.shape = 0.5f; s.base.chord = 0.25f; s.base.spread = 0.0f;
        s.base.engine = 0;
        s.script = [] (Core& c, Params&, double t) { if (t < 2.0 / SR) c.noteOn (57, 100); };
        scenes.push_back (s);
    }
    {
        Scene s;
        s.name = "cal_A2";
        s.base = scenes.back().base;
        s.script = [] (Core& c, Params&, double t) { if (t < 2.0 / SR) c.noteOn (45, 100); };
        scenes.push_back (s);
    }

    // 3. arp chord engine gated by a held chord
    {
        Scene s;
        s.name = "arp_chord";
        s.base = loadFactory (kFactory[0], 1);
        s.base.drone = false;
        s.seconds = 10.0;
        std::vector<NoteEv> ev = { {0.2, 57, 100}, {0.2, 60, 100}, {0.2, 64, 100},
                                   {4.2, 57, 0},  {4.2, 60, 0},  {4.2, 64, 0},
                                   {4.4, 55, 100}, {4.4, 59, 100}, {4.4, 62, 100} };
        s.script = [ev] (Core& c, Params&, double t) { static int idx = 0; playNotes (c, t, ev, idx); };
        scenes.push_back (s);
    }

    // 4. scale arp engine, held notes + spread sweep
    {
        Scene s;
        s.name = "arp_scale";
        s.base = loadFactory (kFactory[1], 2);
        s.base.drone = false;
        s.seconds = 12.0;
        std::vector<NoteEv> ev = { {0.2, 57, 100}, {0.2, 60, 100}, {0.2, 64, 100},
                                   {0.2, 67, 100}, {6.2, 57, 0}, {6.2, 60, 0},
                                   {6.2, 64, 0}, {6.2, 67, 0},
                                   {6.4, 53, 100}, {6.4, 57, 100}, {6.4, 60, 100} };
        s.script = [ev] (Core& c, Params& p, double t) {
            static int idx = 0;
            playNotes (c, t, ev, idx);
            p.spread = (float) (0.5 + 0.5 * std::sin (t * 3.14159 * 0.35));
        };
        scenes.push_back (s);
    }

    // 5. shape sweep on a sustained drone
    {
        Scene s;
        s.name = "shape_sweep";
        s.base = loadFactory (kFactory[2], 0);
        s.seconds = 10.0;
        s.script = [] (Core& c, Params& p, double t) {
            if (t < 2.0 / SR) c.noteOn (48, 100);
            p.shape = (float) (0.5 + 0.5 * std::sin (t * 0.55));
        };
        scenes.push_back (s);
    }

    for (const Scene& s : scenes)
        renderScene (s, dir);

    return 0;
}
