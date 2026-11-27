// chord15_core.h -- portable port of the SxLab Chord v1.5 synth engine
// Original firmware: https://github.com/sx107/sxlab-chord-v15  (MIT, (c) 2026 sx107)
// This file is plain C++17: no JUCE, no RTOS, no STM32 headers.
//
// Rate note: the hardware's PWM carrier is 48 MHz / 1024 = 46875 Hz, but the
// update interrupt fires every RCR+1 = 4 periods, so the DSP really runs at
// 48000000 / 4096 = 11718.75 Hz. Everything above 5.86 kHz aliases -- that is
// the instrument, not a bug. Device samples drive the PWM output stage.
//
// Everything below is a straight re-implementation of FW-Main/Src/engines/*.c,
// lfo.c, synth.c, midi.c with the same integer arithmetic, same LUTs and the
// same MODDED_VERSION build path (see main.h in the firmware).

#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#include "chord15_tables.h"
#include "chord15_output.h"

namespace chord15 {

constexpr double kDeviceRate = 48000000.0 / 4096.0; // 11718.75 Hz
constexpr int    kNumOsc     = 6;
constexpr int    kMidiBase   = 21;
constexpr int    kMidiMax    = 81;
constexpr uint8_t kNone      = 0xFF;

constexpr int VOLUME_PRECISION = 16;
constexpr int VOLUME_MAX       = (1 << VOLUME_PRECISION) - 1;

enum LfoTarget { LFO_COARSE = 0, LFO_FINE, LFO_UNI, LFO_WF, LFO_SCALE, LFO_SPREAD };

// All knob values are 0..1 (they are 0..4095 in the firmware).
struct Params
{
    float fine   = 0.50f;
    float coarse = 0.50f;
    float unison = 0.50f;
    float shape  = 0.30f;
    float chord  = 0.50f;
    float spread = 0.50f;

    float lfoRate[6] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
    float lfoWf[6]   = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f }; // 0.5 = LFO off

    int  engine = 0;      // 0 = chord, 1 = chord arp, 2 = scale arp
    bool drone  = true;   // hardware default: free-running drone
    bool lfoSync = false; // LFO rate knob becomes a note-division selector (host transport)
    bool squareShape = false;
    bool alternateTuning = false;
    bool fineLfoHighPass = false;
    float gainDb = 0.0f;
};

class Core
{
public:
    // ---------------------------------------------------------------- setup
    void prepare (double hostRate)
    {
        hostRate_ = hostRate > 0.0 ? hostRate : 48000.0;
        ratio_    = kDeviceRate / hostRate_;

        const double smoothSec = 0.008;
        smoothCoef_ = 1.0f - (float) std::exp (-1.0 / (smoothSec * kDeviceRate));

        snapParams (true);
        reset();
    }

    void reset()
    {
        std::memset (chPhase, 0, sizeof (chPhase));
        std::memset (acPhase, 0, sizeof (acPhase));
        std::memset (arPhase, 0, sizeof (arPhase));

        for (int i = 0; i < kNumOsc; ++i)
        {
            acVol[i] = 0;
            arNote[i] = kNone;
            arVol[i]  = 0;
            arPressed[i] = 0;
            lfoPhase[i] = 0.0;
            lfoValue[i] = 0;
            lfoRandom[i] = 0xFACE;
            lfoPrevHalf[i] = 0;
            lfoRate[i] = 2047;
            lfoWf[i]   = 2047;
        }

        for (int i = 0; i < 128; ++i)
        {
            noteNext[i] = kNone;
            notePrev[i] = kNone;
            velocity[i] = 0;
            arNoteFwd[i] = kNone;
        }

        stackLast = kNone;
        lastMidi  = kNone;
        acFpselPrev = arFpselPrev = 0xFF;
        arRotate = 0;
        acLastMidi = kNone;
        lfoCurrent = 0;
        pb = 8192;
        modWheel = 0;

        pwmOutput = {};
        fineLfoMemory = 0;
        dcIn = dcOut = 0.0f;
        devCur = 0.0f;
        acc = 1.0;
        gate = 0.0f;
        gateTarget = 0.0f;
        firstTick_ = true;
    }

    // ------------------------------------------------------------------ MIDI
    void noteOn (int note, int vel)
    {
        if (note < kMidiBase || note > kMidiMax)
            return;
        if (vel <= 0) { noteOff (note); return; }

        velocity[note] = (uint8_t) (vel > 127 ? 127 : vel);
        pushNote (note);

        if (engineTarget_ == 2)
            updateArpStack (kNone);
    }

    void noteOff (int note)
    {
        if (note < kMidiBase || note > kMidiMax)
            return;
        velocity[note] = 0;
        popNote (note);

        if (engineTarget_ == 2)
            updateArpStack (kNone);
    }

    void allNotesOff()
    {
        for (int i = 0; i < 128; ++i)
        {
            noteNext[i] = notePrev[i] = kNone;
            velocity[i] = 0;
        }
        stackLast = kNone;
    }

    void setPitchBend (float bipolar)     // -1..1
    {
        float v = 0.5f + 0.5f * bipolar;
        v = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
        pb = (uint16_t) (v * 16383.0f);
    }

    void setModWheel (float v01)          // 0..1
    {
        v01 = v01 < 0.0f ? 0.0f : (v01 > 1.0f ? 1.0f : v01);
        modWheel = (uint8_t) (v01 * 127.0f + 0.5f);
    }

    // Host transport, called once per audio block. In sync mode the LFO phase is
    // derived from the musical position instead of being accumulated.
    void setTransport (double ppqPosition, double bpm, bool isPlaying, bool hasPpq = true)
    {
        ppq_      = ppqPosition;
        bpm_      = (bpm > 1.0 && bpm < 1000.0) ? bpm : 120.0;
        playing_  = isPlaying;
        ppqValid_ = hasPpq;
    }

    // Test hook for the offline harness (no effect on audio)
    int16_t lfoValueAt (int i) const { return (i >= 0 && i < 6) ? lfoValue[i] : 0; }
    float gateLevel() const { return gate; }

    // --------------------------------------------------------------- process
    float process (const Params& p)
    {
        setTargets (p);

        squareShape = p.squareShape;
        alternateTuning = p.alternateTuning;
        fineLfoHighPass = p.fineLfoHighPass;

        double area = 0.0;
        double remaining = ratio_;
        while (remaining >= 1.0 - acc)
        {
            const double span = 1.0 - acc;
            area += pwmOutput.render (devCur, acc, 1.0);
            remaining -= span;
            acc = 0.0;
            devCur = deviceTick();
        }
        area += pwmOutput.render (devCur, acc, acc + remaining);
        acc += remaining;

        float out = static_cast<float> (area / ratio_);

        // output stage: gain, DC blocker (the hardware is AC coupled)
        out *= gainLin();

        const float r = 0.9995f;
        dcOut = out - dcIn + r * dcOut;
        dcIn  = out;

        if (dcOut >  1.0f) dcOut =  1.0f;
        if (dcOut < -1.0f) dcOut = -1.0f;
        return dcOut;
    }

private:
    // ----------------------------------------------------------- parameters
    void setTargets (const Params& p)
    {
        auto cl = [] (float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };

        target[0] = cl (p.fine)   * 4095.0f;
        target[1] = cl (p.coarse) * 4095.0f;
        target[2] = cl (p.unison) * 4095.0f;
        target[3] = cl (p.shape)  * 4095.0f;
        target[4] = cl (p.chord)  * 4095.0f;
        target[5] = cl (p.spread) * 4095.0f;

        for (int i = 0; i < 6; ++i)
        {
            target[6 + i]      = cl (p.lfoRate[i]) * 4095.0f;
            target[6 + 6 + i]  = cl (p.lfoWf[i])   * 4095.0f;
        }

        engineTarget_ = (p.engine < 0) ? 0 : (p.engine > 2 ? 2 : p.engine);
        droneTarget_  = p.drone;
        syncTarget_   = p.lfoSync;
        gainTargetDb_ = p.gainDb;
    }

    void snapParams (bool force)
    {
        const Params d;
        const float init[18] = {
            d.fine * 4095.0f, d.coarse * 4095.0f, d.unison * 4095.0f,
            d.shape * 4095.0f, d.chord * 4095.0f, d.spread * 4095.0f,
            d.lfoRate[0] * 4095.0f, d.lfoRate[1] * 4095.0f, d.lfoRate[2] * 4095.0f,
            d.lfoRate[3] * 4095.0f, d.lfoRate[4] * 4095.0f, d.lfoRate[5] * 4095.0f,
            d.lfoWf[0] * 4095.0f, d.lfoWf[1] * 4095.0f, d.lfoWf[2] * 4095.0f,
            d.lfoWf[3] * 4095.0f, d.lfoWf[4] * 4095.0f, d.lfoWf[5] * 4095.0f
        };

        for (int i = 0; i < 18; ++i)
        {
            target[i] = init[i];
            smooth[i] = init[i];
        }

        kFine   = smooth[0]; kCoarse = smooth[1]; kUni = smooth[2];
        kShape  = smooth[3]; kChord  = smooth[4]; kSpread = smooth[5];

        for (int i = 0; i < 6; ++i)
        {
            lfoRate[i] = (uint16_t) smooth[6 + i];
            lfoWf[i]   = (uint16_t) smooth[12 + i];
        }

        gainDbSmooth_ = d.gainDb;
        gainTargetDb_ = d.gainDb;
        engine_ = engineTarget_ = 0;
        drone_ = droneTarget_ = true;
        (void) force;
    }

    void smoothParams()
    {
        for (int i = 0; i < 18; ++i)
            smooth[i] += (target[i] - smooth[i]) * smoothCoef_;
    }

    float gainLin() const
    {
        float db = gainDbSmooth_;
        return db <= -23.9f ? 0.0f : (float) std::pow (10.0, db / 20.0);
    }

    // ------------------------------------------------------------- MIDI note
    void pushNote (uint8_t note)
    {
        if (stackLast == note || notePrev[note] != kNone || noteNext[note] != kNone)
            return;

        if (stackLast != kNone)
        {
            noteNext[stackLast] = note;
            notePrev[note]      = stackLast;
        }
        else
        {
            notePrev[note] = kNone;
        }

        noteNext[note] = kNone;
        stackLast      = note;
    }

    void popNote (uint8_t note)
    {
        if (note == stackLast)
        {
            stackLast = notePrev[note];
            notePrev[note] = noteNext[note] = kNone;
            if (stackLast != kNone)
                noteNext[stackLast] = kNone;
            return;
        }

        if (notePrev[note] != kNone) noteNext[notePrev[note]] = noteNext[note];
        if (noteNext[note] != kNone) notePrev[noteNext[note]] = notePrev[note];
        notePrev[note] = noteNext[note] = kNone;
    }

    uint8_t monoNote() const
    {
        if (stackLast < kMidiBase || stackLast > kMidiMax)
            return kNone;
        return stackLast;
    }

    void polyNotes (uint8_t* ret, int n) const
    {
        uint8_t cur = stackLast;
        int filler = n;

        for (int i = 0; i < n; ++i)
        {
            if (cur == kNone) { filler = i; break; }
            ret[i] = cur;
            cur = notePrev[cur];
        }

        for (int i = filler; i < n; ++i)
            ret[i] = kNone;
    }

    // ------------------------------------------------------------------ LFO
    void lfoTick()
    {
        lfoCurrent = (uint8_t) (lfoCurrent >= 5 ? 0 : lfoCurrent + 1);
        const int i = lfoCurrent;

        if (sync_)
        {
            // Eight steps of the RATE knob: 4 bars .. 1/32 note, as on the hardware
            const int idx = static_cast<int> (target[6 + i]) >> 9;
            const double lengthBeats = 16.0 / (double) (1u << idx);
            // Each oscillator is serviced once every six device ticks.
            const double p = playing_ && ppqValid_
                ? ppq_ / lengthBeats
                : lfoPhase[i] + 6.0 * bpm_ / (60.0 * kDeviceRate * lengthBeats);
            lfoPhase[i] = p - std::floor (p);
        }
        else
        {
            lfoPhase[i] += (double) lfoInc[i] / 524288.0;
            if (lfoPhase[i] >= 1.0) lfoPhase[i] -= 1.0;
        }

        int32_t raw  = (int32_t) (lfoPhase[i] * 8192.0) & 0x1FFF;
        const uint8_t half = (uint8_t) ((raw >> 12) & 1);
        int32_t fin = 0;

        const uint16_t wfv = lfoWf[i];

        if (wfv > 2048 - 32 && wfv < 2048 + 32)
        {
            fin = 0;
        }
        else if (wfv < 2048)
        {
            const uint16_t amp = (uint16_t) (2047 - wfv);           // triangle
            uint16_t r = half ? (uint16_t) (raw & 0xFFF)
                              : (uint16_t) (4095 - (raw & 0xFFF));
            fin = ((int32_t) r - 2048) * (int32_t) amp >> 11;
        }
        else if (wfv < 2048 + 1024 + 256 + 128)
        {
            uint16_t amp = (uint16_t) (wfv - 2048);                 // square
            if (amp < 1024)       amp = (uint16_t) (amp >> 1);
            else if (amp < 1024 + 256) amp = (uint16_t) (512 + ((amp - 1024) << 1));
            else                  amp = 1023;
            if (amp > 1023) amp = 1023;

            int32_t r = (half == 1) ? 0 : 4095;
            fin = ((r - 2048) * (int32_t) amp) >> 10;
        }
        else
        {
            if (lfoPrevHalf[i] != half)                             // sample & hold
            {
                for (int it = 0; it < 8; ++it)
                {
                    uint16_t lsb = (uint16_t) (lfoRandom[i] & 1);
                    lfoRandom[i] = (uint16_t) (lfoRandom[i] >> 1);
                    lfoRandom[i] ^= (uint16_t) ((0u - (uint32_t) lsb) & 0xB400u);
                }
            }

            const uint16_t morph  = (uint16_t) (wfv - (2048 + 1024 + 256 + 128));
            const uint16_t sh     = (uint16_t) ((lfoRandom[i] >> 4) & (0xFF << 4));
            const uint16_t square = (half == 1) ? 0 : 4095;

            if (morph < 256)
            {
                int32_t r = ((int32_t) (square - 2048)) * (256 - (int32_t) morph)
                          + ((int32_t) sh - 2048) * (int32_t) morph;
                fin = r >> 8;
            }
            else
            {
                fin = (int32_t) sh - 2048;
            }
        }

        if (i == LFO_FINE)
        {
            if (fineLfoHighPass)
            {
                fineLfoMemory = (fin + fineLfoMemory * 127) >> 7;
                fin -= fineLfoMemory;
            }
            else
                fineLfoMemory = 0;
        }
        lfoValue[i] = (int16_t) fin;
        lfoPrevHalf[i] = half;
    }

    void lfoUpdate()
    {
        for (int i = 0; i < 6; ++i)
        {
            const uint16_t val = lfoRate[i];
            const uint16_t low = lfo_freq_lut[val >> 4];
            const uint16_t high = lfo_freq_lut[(val >> 4) + 1];
            lfoInc[i] = (uint16_t) ((int32_t) low + (((int32_t) low - (int32_t) high) * (int32_t) (val & 0xF) >> 4));
        }
    }

    // --------------------------------------------------------------- helpers
    static inline uint16_t interpLut (const uint16_t* lut, int32_t v, int16_t& lowOut)
    {
        const uint16_t lo = lut[v >> 4];
        const uint16_t hi = lut[(v >> 4) + 1];
        lowOut = (int16_t) lo;
        const int32_t frac = v & 0xF;
        const int32_t d = ((int32_t) lo - (int32_t) hi) * frac >> 4;
        return (uint16_t) ((int32_t) lo + d);
    }

    static inline int32_t waveMorph (uint32_t phaseIdx, uint32_t wf, bool square, uint16_t pwm)
    {
        int32_t v = (int32_t) phaseIdx;

        if (! square)
        {
            if ((uint32_t) v < wf) v = v * 1023 / (int32_t) wf;
            else                   v = 1023 - (int32_t) (((uint32_t) v - wf) * 1023u / (2048u - wf));
        }
        else
        {
            if (pwm < 512)
            {
                uint32_t vSaw = 1023u - ((uint32_t) v >> 1);
                uint32_t vSq  = (uint32_t) v < 1024u ? 1023u : 0u;
                v = (int32_t) ((vSaw * (511u - pwm) + vSq * pwm) >> 9);
            }
            else
            {
                v = ((uint32_t) v < 1024u + ((pwm - 512u) >> 1)) ? 1023 : 0;
            }
        }

        return v;
    }

    static inline int32_t clamp4095 (int32_t v)
    {
        return v < 0 ? 0 : (v > 4095 ? 4095 : v);
    }

    static inline uint32_t phaseIndex (double ph)
    {
        return ((uint32_t) (ph * 2048.0)) & 2047u;   // (phase>>6)&2047 -> cycle 2^17
    }

    // ---------------------------------------------------------- device tick
    float deviceTick()
    {
        smoothParams();

        // knobs (0..4095), smoothed
        kFine   = smooth[0];
        kCoarse = smooth[1];
        kUni    = smooth[2];
        kShape  = smooth[3];
        kChord  = smooth[4];
        kSpread = smooth[5];

        for (int i = 0; i < 6; ++i)
        {
            lfoRate[i] = (uint16_t) smooth[6 + i];
            lfoWf[i]   = (uint16_t) smooth[6 + 6 + i];
        }

        gainDbSmooth_ += (gainTargetDb_ - gainDbSmooth_) * smoothCoef_;
        drone_ = droneTarget_;
        sync_  = syncTarget_;

        if (sync_ && playing_ && ppqValid_)
            ppq_ += bpm_ / (60.0 * kDeviceRate);

        // engine switch: the firmware keeps per-engine state alive, we do too
        if (engineTarget_ != engine_) { engine_ = engineTarget_; } // silence across switch

        lfoUpdate();
        lfoTick();

        int32_t so = 1024;

        switch (engine_)
        {
            case 0: so = processChord();    break;
            case 1: so = processArpChord(); break;
            default: so = processArp();     break;
        }

        if (so < 0) so = 0;
        if (so > 1023) so = 1023;

        return ((float) so - 512.0f) / 512.0f;
    }

    // ------------------------------------------------------- engine 0: chord
    int32_t processChord()
    {
        // waveform
        int32_t rawWf = (int32_t) kShape + lfoValue[LFO_WF] + ((int32_t) modWheel << 5);
        rawWf = clamp4095 (rawWf);
        const bool square = squareShape && rawWf >= 2048;
        const auto pwm = static_cast<uint16_t> (square ? rawWf - 2048 : 0);
        if (squareShape && ! square)
            rawWf *= 2;
        const uint32_t wf = wf_lut[1023 - (rawWf >> 2)];

        // base pitch from the last held note (hardware default note 57)
        if (monoNote() != kNone) lastMidi = monoNote();
        uint32_t basePitch = midi_lut[57 - kMidiBase];
        if (lastMidi != kNone && lastMidi >= kMidiBase && lastMidi <= kMidiMax)
            basePitch = midi_lut[lastMidi - kMidiBase];

        // fine
        int32_t fine = clamp4095 ((int32_t) kFine + lfoValue[LFO_FINE]);
        int16_t dummy;
        uint16_t fpReady = interpLut (fine_lut, fine, dummy);
        basePitch = basePitch * fpReady >> 14;

        // coarse
        int32_t coarse = clamp4095 ((int32_t) kCoarse + lfoValue[LFO_COARSE]);
        int cp = coarse / 164; if (cp > 24) cp = 24;
        basePitch = basePitch * coarse_lut[cp] >> 14;

        // pitch bend
        int32_t finePB = (int32_t) (pb >> 2);
        if (finePB > 4095) finePB = 4095;
        uint16_t pbReady = interpLut (pitchbend_lut, finePB, dummy);
        basePitch = basePitch * pbReady >> 14;

        // unison
        int32_t unison = clamp4095 ((int32_t) kUni + lfoValue[LFO_UNI]);
        uint16_t uniSpread = 0;
        if (unison > (2048 + 100))
        {
            int32_t idx = (unison - (2048 + 100)) >> 2;
            if (idx > 512) idx = 512;
            uniSpread = uni_lut[idx];
        }

        // spread / scale: the firmware quantises the pot to 6 / 8 positions
        const int spreadIdx = quantIdx (kSpread, 6, 683);
        const int scaleIdx  = quantIdx (kChord,  8, 512);

        int32_t spreadV = clamp4095 (spreadIdx * 683 + 341 + lfoValue[LFO_SPREAD]);
        int32_t scaleV  = clamp4095 (scaleIdx  * 512 + 256 + lfoValue[LFO_SCALE]);
        spreadV /= 683;
        scaleV  /= 512;

        if (spreadV > 5) spreadV = 5;
        if (scaleV  > 7) scaleV  = 7;

        int32_t so = 0;

        for (int i = 0; i < kNumOsc; ++i)
        {
            const int uniIndex = i - 2;
            uint32_t cur = basePitch;

            cur = cur * scales_lut[scaleV][spread_lut[spreadV][i]] >> 13;

            if (unison >= 2048)
                cur = cur * (uint32_t) (1024 + (int32_t) uniSpread * uniIndex) >> 10;
            else
            {
                const uint32_t bp = basePitch * scales_lut[scaleV][0] >> 13;
                cur = bp + ((int32_t) (cur - bp) * unison >> 11);
            }

            chPhase[i] += (double) cur / 131072.0;
            while (chPhase[i] >= 1.0) chPhase[i] -= 1.0;

            int32_t v = (int32_t) phaseIndex (chPhase[i]);
            v = waveMorph ((uint32_t) v, wf, square, pwm);

            if (unison > 256)
                so += v;
            else if (i == 0)
                so += (v * (256 + (256 - unison))) >> 8;
            else
                so += (v * unison) >> 8;
        }

        so /= 7;

        // gate: drone on = always, otherwise only while a note is held
        const bool active = drone_ || monoNote() != kNone;
        gateTarget = active ? 1.0f : 0.0f;
        if (firstTick_) { gate = gateTarget; firstTick_ = false; }
        const float g = fadeStep();

        return (int32_t) (512.0f + ((float) (so - 512) * g));
    }

    // -------------------------------------------------- engine 1: chord arp
    int32_t processArpChord()
    {
        int32_t rawWf = (int32_t) kShape + lfoValue[LFO_WF] + ((int32_t) modWheel << 5);
        rawWf = clamp4095 (rawWf);
        const bool square = squareShape && rawWf >= 2048;
        const auto pwm = static_cast<uint16_t> (square ? rawWf - 2048 : 0);
        if (squareShape && ! square)
            rawWf *= 2;
        uint32_t wf = wf_lut[1023 - (rawWf >> 2)];
        wf = (wf * 3500) >> 12;

        if (monoNote() != kNone) acLastMidi = monoNote();
        uint32_t basePitch = midi_lut[57 - kMidiBase];
        if (acLastMidi != kNone && acLastMidi >= kMidiBase && acLastMidi <= kMidiMax)
            basePitch = midi_lut[acLastMidi - kMidiBase];

        // spread pot selects which oscillator is re-triggered
        const int fpselIdx = quantIdx (kSpread, 6, 683);
        int32_t spreadV = clamp4095 (fpselIdx * 683 + lfoValue[LFO_SPREAD]);
        int fpsel = spreadV / 683;
        if (fpsel > 5) fpsel = 5;

        if (fpsel != acFpselPrev || monoNote() != kNone)
            acVol[fpsel] = VOLUME_MAX;
        acFpselPrev = fpsel;

        // coarse
        int32_t coarse = clamp4095 ((int32_t) kCoarse + lfoValue[LFO_COARSE]);
        int cp = coarse / 164; if (cp > 24) cp = 24;
        basePitch = basePitch * coarse_lut[cp] >> 14;

        // fine
        int32_t fine = clamp4095 ((int32_t) kFine + lfoValue[LFO_FINE]);
        int16_t dummy;
        uint16_t fpReady = interpLut (fine_lut, fine, dummy);
        basePitch = basePitch * fpReady >> 14;

        // pitch bend
        int32_t finePB = (int32_t) (pb >> 2);
        if (finePB > 4095) finePB = 4095;
        uint16_t pbReady = interpLut (pitchbend_lut, finePB, dummy);
        basePitch = basePitch * pbReady >> 14;

        // unison -> decay time for the re-triggered oscillator
        int32_t unison = clamp4095 ((int32_t) kUni + lfoValue[LFO_UNI]);
        uint16_t decay = (uint16_t) (1023 - (unison >> 2));
        decay = (uint16_t) (wf_lut[decay] >> 1);

        const int scaleIdx = quantIdx (kChord, 8, 512);
        int32_t scaleV = clamp4095 (scaleIdx * 512 + 256 + lfoValue[LFO_SCALE]);
        scaleV /= 512;
        if (scaleV > 7) scaleV = 7;

        int32_t so = 0;

        for (int i = 0; i < kNumOsc; ++i)
        {
            uint32_t cur = basePitch;
            cur = cur * scales_lut[scaleV][i] >> 13;
            cur = (cur * 1025) >> 10;

            acPhase[i] += (double) cur / 131072.0;
            while (acPhase[i] >= 1.0) acPhase[i] -= 1.0;

            int32_t v = (int32_t) phaseIndex (acPhase[i]);
            v = waveMorph ((uint32_t) v, wf, square, pwm);
            v -= 511;

            if (drone_)
                acVol[i] = VOLUME_MAX;
            else
            {
                v = (int32_t) (((int64_t) v * acVol[i]) >> VOLUME_PRECISION);
                acVol[i] = (int32_t) (((int64_t) acVol[i] * (32767 - decay)) >> 15);
            }

            so += v;
        }

        so /= 6;
        return so + 512;
    }

    // --------------------------------------------------- engine 2: scale arp
    int32_t processArp()
    {
        int32_t rawWf = (int32_t) kShape + lfoValue[LFO_WF] + ((int32_t) modWheel << 5);
        rawWf = clamp4095 (rawWf);
        const bool square = squareShape && rawWf >= 2048;
        const auto pwm = static_cast<uint16_t> (square ? rawWf - 2048 : 0);
        if (squareShape && ! square)
            rawWf *= 2;
        uint32_t wf = wf_lut[1023 - (rawWf >> 2)];
        wf = (wf * 3500) >> 12;

        // scale quantised to 9 entries with its own divider (456)
        const int scaleIdx = quantIdx (kChord, 9, 456);
        int32_t scaleV = clamp4095 (scaleIdx * 456 + 228 + lfoValue[LFO_SCALE]);
        scaleV /= 456;
        if (scaleV > 8) scaleV = 8;

        // coarse
        int32_t coarse = clamp4095 ((int32_t) kCoarse + lfoValue[LFO_COARSE]);
        int cp = coarse / 164; if (cp > 24) cp = 24;

        // step selector inside the scale
        const int div = arp_scales_notes_lengthdiv[scaleV];
        int32_t spreadV = clamp4095 ((int32_t) kSpread + lfoValue[LFO_SPREAD]);
        int fpsel = spreadV / (div > 0 ? div : 1);
        const int len = arp_scales_notes_length[scaleV];
        if (fpsel >= len) fpsel = len - 1;

        if (fpsel != arFpselPrev)
            updateArpStack ((uint8_t) (57 + cp - 24 + arp_scales_notes_lut[scaleV][fpsel]));
        arFpselPrev = fpsel;

        // unison -> decay
        int32_t unison = clamp4095 ((int32_t) kUni + lfoValue[LFO_UNI]);
        uint16_t decay = (uint16_t) (1023 - (unison >> 2));
        decay = (uint16_t) (wf_lut[decay] >> 1);

        // fine / bend
        int32_t fine = clamp4095 ((int32_t) kFine + lfoValue[LFO_FINE]);
        int16_t dummy;
        uint16_t fpReady = interpLut (fine_lut, fine, dummy);

        int32_t finePB = (int32_t) (pb >> 2);
        if (finePB > 4095) finePB = 4095;
        uint16_t pbReady = interpLut (pitchbend_lut, finePB, dummy);

        int32_t so = 0;

        for (int i = 0; i < kNumOsc; ++i)
        {
            const uint8_t note = arNote[i];
            if (note == kNone)
                continue;

            if (arVol[i] == 0)
            {
                arPressed[i] = 0;
                arNoteFwd[note] = kNone;
                arNote[i] = kNone;
                continue;
            }

            if (note < kMidiBase || note > kMidiMax)
                continue;

            uint32_t phinc = midi_lut[note - kMidiBase];
            phinc = (phinc * fpReady) >> 14;
            phinc = (phinc * pbReady) >> 14;

            if (alternateTuning)
            {
                const uint32_t root = ((midi_lut[kMidiMax - kMidiBase] * fpReady >> 14) * pbReady) >> 14;
                const int distance = kMidiMax - note;
                const int octave = (distance + 11) / 12;
                const int semitone = (12 - (distance % 12)) % 12;
                phinc = ((root >> octave) * coarse_lut[semitone + 12]) >> 14;
            }

            arPhase[i] += (double) phinc / 131072.0;
            while (arPhase[i] >= 1.0) arPhase[i] -= 1.0;

            int32_t v = (int32_t) phaseIndex (arPhase[i]);
            v = waveMorph ((uint32_t) v, wf, square, pwm);
            v -= 511;
            v = (int32_t) (((int64_t) v * arVol[i]));

            if (! arPressed[i] || ! drone_)
                arVol[i] = (int32_t) (((int64_t) arVol[i] * (32767 - decay)) >> 15);

            so += v;
        }

        so /= 3;                       // firmware MODDED_VERSION path
        so >>= VOLUME_PRECISION;
        return so + 512;
    }

    // ------------------------------------------------------ voice allocation
    void updateArpStack (uint8_t addNote)
    {
        uint8_t tmp[kNumOsc];
        uint8_t isPlaying[kNumOsc] = {0, 0, 0, 0, 0, 0};
        uint8_t notFound[kNumOsc];
        int nnf = 0, nFree = kNumOsc;

        if (addNote != kNone)
        {
            tmp[0] = addNote;
            polyNotes (tmp + 1, kNumOsc - 1);
        }
        else
        {
            polyNotes (tmp, kNumOsc);
        }

        for (int i = 0; i < kNumOsc; ++i)
        {
            const uint8_t n = tmp[i];
            if (n == kNone) break;

            if (arNoteFwd[n] != kNone && arNote[arNoteFwd[n]] == n)
            {
                const uint8_t osc = arNoteFwd[n];
                if (n == addNote && addNote != kNone)
                    arVol[osc] = VOLUME_MAX >> 1;
                else
                {
                    arVol[osc] = VOLUME_MAX - (((int32_t) (127 - velocity[n])) << (VOLUME_PRECISION - 7));
                    isPlaying[osc] = 1;
                }
                arNote[osc] = n;
                --nFree;
            }
            else
            {
                notFound[nnf++] = n;
            }
        }

        if (nnf != 0 && nFree != 0)
        {
            int idx = 0;
            uint8_t newRotate = kNone;

            for (int i = 0; i < kNumOsc; ++i)
            {
                const int osc = (i + arRotate) % kNumOsc;
                if (! isPlaying[osc])
                {
                    newRotate = (uint8_t) osc;
                    if (idx >= nnf) break;

                    const uint8_t n = notFound[idx++];
                    if (n == kNone) break;

                    if (n == addNote && addNote != kNone)
                        arVol[osc] = VOLUME_MAX >> 1;
                    else
                    {
                        arVol[osc] = VOLUME_MAX - (((int32_t) (127 - velocity[n])) << (VOLUME_PRECISION - 7));
                        isPlaying[osc] = 1;
                    }
                    arNote[osc] = n;
                    arNoteFwd[n] = (uint8_t) osc;
                }
            }

            if (newRotate != kNone)
                arRotate = newRotate;
        }

        for (int i = 0; i < kNumOsc; ++i)
            arPressed[i] = isPlaying[i];
    }

    // --------------------------------------------------------------- helpers
    static int quantIdx (float raw, int steps, int div)
    {
        int idx = (int) ((raw < 0.0f ? 0.0f : raw) / (float) div);
        if (idx > steps - 1) idx = steps - 1;
        return idx;
    }

    float fadeStep()
    {
        const float step = 1.0f / (0.004f * (float) kDeviceRate);   // 4 ms
        if (gate < gateTarget)      gate += step;
        else if (gate > gateTarget) gate -= step;
        if (gate < 0.0f) gate = 0.0f;
        if (gate > 1.0f) gate = 1.0f;
        return gate;
    }

    // ----------------------------------------------------------------- state
    double hostRate_ = 48000.0, ratio_ = kDeviceRate / 48000.0, acc = 1.0;
    float  smoothCoef_ = 0.01f;
    float  devCur = 0.0f;
    HardwareOutput pwmOutput;
    int32_t fineLfoMemory = 0;
    bool squareShape = false, alternateTuning = false, fineLfoHighPass = false;
    float  dcIn = 0.0f, dcOut = 0.0f;
    float  gate = 0.0f, gateTarget = 0.0f;
    bool   firstTick_ = true;

    float target[18] {};
    float smooth[18] {};
    float knob[18] {};

    float kFine = 2047.0f, kCoarse = 2047.0f, kUni = 2047.0f;
    float kShape = 1228.0f, kChord = 2047.0f, kSpread = 2047.0f;

    int   engine_ = 0, engineTarget_ = 0;
    bool  drone_ = true, droneTarget_ = true;
    bool  sync_ = false, syncTarget_ = false;
    double ppq_ = 0.0, bpm_ = 120.0;
    bool  playing_ = false;
    bool  ppqValid_ = true;
    float gainDbSmooth_ = 0.0f, gainTargetDb_ = 0.0f;

    uint16_t pb = 8192;
    uint8_t  modWheel = 0;

    uint8_t stackLast = kNone;
    uint8_t noteNext[128] {}, notePrev[128] {}, velocity[128] {};
    uint8_t lastMidi = kNone;

    double chPhase[kNumOsc] {}, acPhase[kNumOsc] {}, arPhase[kNumOsc] {};
    int32_t acVol[kNumOsc] {};
    uint8_t acLastMidi = kNone;
    int acFpselPrev = 0xFF;

    uint8_t arNote[kNumOsc] {}, arPressed[kNumOsc] {};
    int32_t arVol[kNumOsc] {};
    uint8_t arNoteFwd[128] {};
    uint8_t arRotate = 0;
    int arFpselPrev = 0xFF;

    double  lfoPhase[6] {};
    uint16_t lfoInc[6] {};
    uint16_t lfoRate[6] {};
    uint16_t lfoWf[6] {};
    int16_t lfoValue[6] {};
    uint16_t lfoRandom[6] {};
    uint8_t lfoPrevHalf[6] {};
    uint8_t lfoCurrent = 0;
};

} // namespace chord15
