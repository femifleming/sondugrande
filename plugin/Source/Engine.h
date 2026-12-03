// Sondugrande plug-in: the sound engine, ported from the application's sondugrande/audio.py.
//
// The sound is what comes in: the last few seconds of the track are kept as SoundGrain's table
// (FREEZE holds them). Every drawn trajectory is a stream of grains and a source in the room: its
// ball walks the trajectory one point per timer tick (25 ms by default, as SoundGrain's timer),
// the point's place on the floor picks where in the sound the grains are read (left to right) and
// SoundGrain's Y-axis transposition (back to front), and the point's place in the room is where
// the stream is heard: 1/r level, a propagation delay that Doppler-shifts moving sounds, air
// absorption, near-field spread and grain scatter, encoded to Ambisonics (ACN / SN3D) at up to
// 7th order. A room reverb comes from all round (1st order). The scene goes out as it is, or
// decoded for headphones (the app's 7th-order magnitude-least-squares KEMAR decoder), two
// loudspeakers or a loudspeaker layout (the app's AllRAD decoders).
//
// High resolution: places are worked out every 32 samples and the gains, delays and filters
// glide per sample between, so a fast trajectory stays smooth at 7th order.
//
// The engine runs in fixed blocks of kBlock samples (the plug-in's latency): the headphone
// decoder is a fast convolution over exactly those blocks.
//
// Part of Sondugrande, a derivative of SoundGrain (Olivier Belanger), GPL version 3 or later.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Ambi.h"
#include "Space.h"
#include "BinauralData.h"
#include "SpeakerData.h"
#include <atomic>
#include <vector>

namespace sdg
{
constexpr int kMaxStreams = 16;     // as the application
constexpr int kMaxPoints = 16384;   // per trajectory
constexpr int kBlock = 256;         // the engine's block, and the plug-in's latency
constexpr int kStep = 32;           // places are worked out this often (samples)
constexpr int kCloud = 4;           // grain-scatter points per stream (audio.CLOUD)
constexpr int kMaxGrains = 96;      // per stream

namespace mode { enum { Auto = 0, Ambisonics, Binaural, Stereo, Speakers, Count }; }
inline const char* const kModeName[mode::Count] = { "Auto", "Ambisonics", "Binaural", "Stereo", "Loudspeakers" };

struct Trajectory
{
    std::vector<Vec3> pts;   // canvas units
    bool active = true;
    float speedMs = 25.0f;   // the timer: one point every this many ms
    int step = 1;            // points per tick
};

struct Settings
{
    int mode = mode::Auto, order = 7, layout = 6;
    float memory = 8.0f; bool freeze = false;
    float density = 32.0f, durMs = 200.0f, transpose = 0.0f, posRand = 0.0f, durRand = 0.0f, pitRand = 0.0f;
    bool yPitch = true; float yPitMin = 0.0f, yPitMax = 1.0f;
    float roomM = 5.0f, rolloff = 1.0f, air = 0.5f, doppler = 1.0f, spread = 0.0f, scatterDeg = 0.0f;
    float reverb = 0.0f, reverbTime = 0.6f, turnDeg = 0.0f, turnSpeed = 0.0f, levelDb = -3.0f;
};

// ---------------------------------------------------------------------------------------------
// headphones: the KEMAR filters, convolved block by block (overlap-add, FFT 1024, block 256)
class Binaural
{
public:
    static constexpr int kFftOrder = 10, kN = 1 << kFftOrder, kBins = kN / 2 + 1;

    void prepare (double sr)
    {
        // the filters at this rate: band-limited resampling from 48 kHz (DC gain kept), as the app
        const int n = binaural::kTaps;
        const double ratio = sr / binaural::kRate;
        const int m = std::clamp ((int) std::lround (n * ratio), 8, kN - kBlock);
        const int K = std::min (n / 2, m / 2);
        spectra.assign ((size_t) binaural::kChannels * kBins * 2, 0.0f);
        std::vector<float> h ((size_t) kN * 2);
        for (int c = 0; c < binaural::kChannels; ++c)
        {
            std::vector<double> re ((size_t) K + 1), im ((size_t) K + 1);
            for (int k = 0; k <= K; ++k)
                for (int t = 0; t < n; ++t)
                {
                    const double a = -2.0 * kPi * k * t / n;
                    re[(size_t) k] += binaural::kFilters[c][t] * std::cos (a);
                    im[(size_t) k] += binaural::kFilters[c][t] * std::sin (a);
                }
            std::fill (h.begin(), h.end(), 0.0f);
            for (int t = 0; t < m; ++t)
            {
                double v = re[0];
                for (int k = 1; k <= K; ++k)
                {
                    const double a = 2.0 * kPi * k * t / m;
                    const double w = (2 * k == m || 2 * k == n) ? 1.0 : 2.0;
                    v += w * (re[(size_t) k] * std::cos (a) - im[(size_t) k] * std::sin (a));
                }
                h[(size_t) t] = (float) (v / m);
            }
            fft.performRealOnlyForwardTransform (h.data(), true);
            std::copy (h.begin(), h.begin() + kBins * 2, spectra.begin() + (size_t) c * kBins * 2);
        }
        work.assign ((size_t) kN * 2, 0.0f);
        accL.assign ((size_t) kN * 2, 0.0f); accR.assign ((size_t) kN * 2, 0.0f);
        tailL.assign ((size_t) kN, 0.0f); tailR.assign ((size_t) kN, 0.0f);
    }
    void reset() { std::fill (tailL.begin(), tailL.end(), 0.0f); std::fill (tailR.begin(), tailR.end(), 0.0f); }

    // bus: nch channels of kBlock samples -> left, right (kBlock each)
    void process (const float* const* bus, int nch, float* left, float* right) noexcept
    {
        std::fill (accL.begin(), accL.end(), 0.0f);
        std::fill (accR.begin(), accR.end(), 0.0f);
        for (int c = 0; c < std::min (nch, (int) binaural::kChannels); ++c)
        {
            std::fill (work.begin(), work.end(), 0.0f);
            std::copy (bus[c], bus[c] + kBlock, work.begin());
            fft.performRealOnlyForwardTransform (work.data(), true);
            const float* H = spectra.data() + (size_t) c * kBins * 2;
            const float s = binaural::kSign[c];
            for (int k = 0; k < kBins; ++k)
            {
                const float xr = work[(size_t) (2 * k)], xi = work[(size_t) (2 * k + 1)];
                const float yr = xr * H[2 * k] - xi * H[2 * k + 1], yi = xr * H[2 * k + 1] + xi * H[2 * k];
                accL[(size_t) (2 * k)] += yr; accL[(size_t) (2 * k + 1)] += yi;
                accR[(size_t) (2 * k)] += s * yr; accR[(size_t) (2 * k + 1)] += s * yi;
            }
        }
        fft.performRealOnlyInverseTransform (accL.data());
        fft.performRealOnlyInverseTransform (accR.data());
        for (int i = 0; i < kN; ++i)
        {
            accL[(size_t) i] += tailL[(size_t) i];
            accR[(size_t) i] += tailR[(size_t) i];
        }
        std::copy (accL.begin(), accL.begin() + kBlock, left);
        std::copy (accR.begin(), accR.begin() + kBlock, right);
        // what rings on into the next blocks
        for (int i = 0; i < kN; ++i)
        {
            tailL[(size_t) i] = i + kBlock < kN ? accL[(size_t) (i + kBlock)] : 0.0f;
            tailR[(size_t) i] = i + kBlock < kN ? accR[(size_t) (i + kBlock)] : 0.0f;
        }
    }

private:
    juce::dsp::FFT fft { kFftOrder };
    std::vector<float> spectra, work, accL, accR, tailL, tailR;
};

// ---------------------------------------------------------------------------------------------
// one trajectory's stream: its grains, its place, its paths into the bus
class Stream
{
public:
    Trajectory traj;
    std::atomic<float> nowX { 0 }, nowY { 0 }, nowZ { 0 };
    std::atomic<bool> playing { false };

    void prepare (double sampleRate, uint32_t seed)
    {
        sr = sampleRate;
        traj.pts.reserve ((size_t) kMaxPoints);
        int size = 1; while (size < (int) (0.6 * sr) + kStep + 8) size <<= 1;
        for (auto& d : dly) d.assign ((size_t) size, 0.0f);
        mask = size - 1;
        rng.setSeed ((juce::int64) seed);
        ringTurn = rng.nextFloat() * 6.2831853f;
        ringRate = (0.15f + 0.3f * rng.nextFloat()) * (rng.nextBool() ? 1.0f : -1.0f);
        for (int k = 0; k < kCloud; ++k) { wobblePhase[k] = rng.nextFloat() * 6.2831853f; wobbleRate[k] = 0.5f + 1.2f * rng.nextFloat(); }
        reset();
    }
    void reset()
    {
        for (auto& d : dly) std::fill (d.begin(), d.end(), 0.0f);
        w = 0; phase = 0.0; placed = false; untilNext = 0.0f;
        for (auto& g : grains) g.on = false;
        for (int k = 0; k < kCloud; ++k) { coef[k].fill (0.0f); lp[k] = 0.0f; dlyNow[k] = 2.0f; }
    }
    void restart() { phase = 0.0; placed = false; }

    // one step (m <= kStep samples) at out[c] + offset
    void step (const Settings& s, int order, float yaw, const float* memory, int memSize, juce::int64 writeTotal,
               int memLen, float* const* bus, int offset, int m, float* reverbSend, float level) noexcept
    {
        const int n = (int) traj.pts.size();
        if (n == 0 || ! traj.active) { playing.store (false); placed = false; return; }
        playing.store (true);
        const float dt = (float) m / (float) sr;
        // the ball: one point per tick, step points at a time, round again at the end
        if (n > 1)
        {
            phase += (double) dt * 1000.0 / std::max (1.0f, traj.speedMs) * (double) std::max (1, traj.step);
            phase = std::fmod (phase, (double) n);
        }
        const int i = std::min (n - 1, (int) phase);
        const float f = (float) (phase - i);
        const Vec3 a = traj.pts[(size_t) i], b = i + 1 < n ? traj.pts[(size_t) (i + 1)] : a;
        const Vec3 c = a + (b - a) * f;
        nowX.store (c.x); nowY.store (c.y); nowZ.store (c.z);

        // SoundGrain's X and Y
        float gx, gy;
        space::grainXY (c, gx, gy);
        float pitch = std::exp2 (s.transpose / 12.0f);
        if (s.yPitch) pitch *= s.yPitMin + gy * (s.yPitMax - s.yPitMin);

        // where it is heard
        const Vec3 p = space::rotateZ (space::canvasToAmbi (c), yaw);
        const auto cue = space::distanceCues (p.length(), s.roomM, s.rolloff, s.air, s.doppler);
        const float angle = s.scatterDeg * (float) kPi / 180.0f;
        const int clouds = angle > 1.0e-4f ? kCloud : 1;
        ringTurn += ringRate * dt;
        for (int k = 0; k < kCloud; ++k) wobblePhase[k] += wobbleRate[k] * dt;

        // the grains of this step, into their cloud points
        float buf[kCloud][kStep] {};
        const float durS = std::max (0.005f, s.durMs * 0.001f);
        const float interval = (float) sr / std::max (0.1f, s.density);
        const float amp = 0.25f * level;
        for (int j = 0; j < m; ++j)
        {
            untilNext -= 1.0f;
            if (untilNext <= 0.0f)
            {
                untilNext += interval;
                if (untilNext < 0.0f) untilNext = interval;
                spawn (s, gx, pitch, durS, memLen, writeTotal, memSize, clouds, amp);
            }
            for (auto& g : grains)
            {
                if (! g.on) continue;
                const float t = (float) g.age / (float) g.len;
                const double pos = g.start + (double) g.age * g.rate;
                const float v = read (memory, memSize, pos) * env (t) * g.amp;
                buf[g.cloud][j] += v;
                if (++g.age >= g.len) g.on = false;
            }
            float mono = 0.0f;
            for (int k = 0; k < clouds; ++k) mono += buf[k][j];
            reverbSend[offset + j] += mono;
        }

        // each cloud point: delay (Doppler), air, gains gliding from the last step
        const float target = 2.0f + cue.delay * (float) sr;
        const float kAir = 1.0f - std::exp (-2.0f * (float) kPi * std::min (cue.cutoff, (float) sr * 0.45f) / (float) sr);
        const int nch = ambi::chFor (order);
        for (int k = 0; k < clouds; ++k)
        {
            const Vec3 q = clouds > 1 ? space::scatterPoint (p, angle, k, kCloud, ringTurn, 0.5f + 0.5f * std::sin (wobblePhase[k])) : p;
            auto g = ambi::encode (q, order, s.spread);
            for (int ch = 0; ch < nch; ++ch) g[(size_t) ch] *= cue.gain;
            if (! placed) { coef[k] = g; dlyNow[k] = target; }
            auto& d = dly[k];
            const float d0 = dlyNow[k], dd = (target - d0) / (float) m;
            float sig[kStep];
            float z = lp[k];
            for (int j = 0; j < m; ++j)
            {
                d[(size_t) w] = buf[k][j];
                const float x = herm (d, (double) w - (double) (d0 + dd * (float) (j + 1)));
                w = (w + 1) & mask;
                z += kAir * (x - z);
                sig[j] = z;
            }
            if (k + 1 < clouds) w = (w - m) & mask;   // (every cloud point writes the same span of its own line)
            lp[k] = std::abs (z) < 1.0e-15f ? 0.0f : z;
            dlyNow[k] = target;
            for (int ch = 0; ch < nch; ++ch)
            {
                const float c0 = coef[k][(size_t) ch], c1 = g[(size_t) ch];
                if (c0 == 0.0f && c1 == 0.0f) continue;
                const float dc = (c1 - c0) / (float) m;
                float* o = bus[ch] + offset;
                for (int j = 0; j < m; ++j) o[j] += sig[j] * (c0 + dc * (float) (j + 1));
            }
            coef[k] = g;
            for (int ch = nch; ch < ambi::kCh; ++ch) coef[k][(size_t) ch] = 0.0f;
        }
        placed = true;
    }

private:
    struct Grain { double start = 0; double rate = 1; int len = 1, age = 0; float amp = 0; int cloud = 0; bool on = false; };

    void spawn (const Settings& s, float gx, float pitch, float durS, int memLen, juce::int64 writeTotal, int memSize, int clouds, float amp) noexcept
    {
        Grain* g = nullptr;
        for (auto& c : grains) if (! c.on) { g = &c; break; }
        if (g == nullptr) return;
        const float dur = durS * (1.0f + s.durRand * (rng.nextFloat() * 2.0f - 1.0f) * 0.9f);
        const double rate = std::abs (pitch) * std::exp2 (s.pitRand * (rng.nextFloat() * 2.0f - 1.0f));
        g->len = std::max (8, (int) (dur * sr));
        g->rate = rate;
        const double span = g->len * rate;
        // the place in the kept sound: x from its oldest to its newest sample, the grain ending
        // before the newest
        const double room = std::max (0.0, (double) memLen - span - 4.0);
        double at = gx * room + (double) s.posRand * memLen * (rng.nextFloat() * 2.0f - 1.0f);
        at = std::clamp (at, 0.0, room);
        g->start = (double) writeTotal - (double) memLen + at;
        g->start = std::max (g->start, (double) writeTotal - (double) memSize + 8.0);
        g->age = 0; g->amp = amp; g->on = true;
        g->cloud = clouds > 1 ? (nextCloud++ % kCloud) : 0;
    }
    // SoundGrain's grain envelope: CosTable [(0,0), (2440,1), (5751,1), (8191,0)]
    static float env (float t) noexcept
    {
        constexpr float a = 2440.0f / 8191.0f, b = 5751.0f / 8191.0f;
        if (t < a) return 0.5f - 0.5f * std::cos ((float) kPi * t / a);
        if (t < b) return 1.0f;
        return 0.5f + 0.5f * std::cos ((float) kPi * (t - b) / (1.0f - b));
    }
    static float read (const float* mem, int size, double pos) noexcept
    {
        const double fl = std::floor (pos);
        const auto i = (juce::int64) fl;
        const float t = (float) (pos - fl);
        auto at = [&] (juce::int64 k) { k %= size; if (k < 0) k += size; return mem[k]; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }
    float herm (const std::vector<float>& x, double pos) const noexcept
    {
        const double fl = std::floor (pos);
        const int i = (int) fl; const float t = (float) (pos - fl);
        const float y0 = x[(size_t) ((i - 1) & mask)], y1 = x[(size_t) (i & mask)], y2 = x[(size_t) ((i + 1) & mask)], y3 = x[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    double sr = 48000.0, phase = 0.0;
    bool placed = false;
    float untilNext = 0.0f;
    int nextCloud = 0;
    std::array<Grain, kMaxGrains> grains {};
    std::vector<float> dly[kCloud];
    int mask = 0, w = 0;
    float dlyNow[kCloud] {}, lp[kCloud] {};
    ambi::Coefs coef[kCloud] {};
    float ringTurn = 0, ringRate = 0.3f, wobblePhase[kCloud] {}, wobbleRate[kCloud] {};
    juce::Random rng;
};

// ---------------------------------------------------------------------------------------------
class Engine
{
public:
    Stream streams[kMaxStreams];
    std::atomic<int> orderNow { 7 }, modeNow { mode::Binaural };
    std::atomic<float> peak { 0 };
    std::vector<float> memory;            // the kept sound (mono)
    std::atomic<juce::int64> written { 0 };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        memory.assign ((size_t) (sr * 20.0) + 16, 0.0f);
        memSize = (int) memory.size();
        written.store (0);
        for (int k = 0; k < kMaxStreams; ++k) streams[k].prepare (sr, 0x5D6 + 7919u * (uint32_t) k);
        binaural.prepare (sr);
        for (auto& b : bus) b.assign ((size_t) kBlock, 0.0f);
        send.assign ((size_t) kBlock, 0.0f);
        revOut.assign ((size_t) (4 * kBlock), 0.0f);
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) kBlock, 2 };
        for (auto& r : rev) { r.reset(); r.setSampleRate (sr); }
        int pd = 1; while (pd < (int) (0.05 * sr) + 8) pd <<= 1;
        pre.assign ((size_t) pd, 0.0f); preMask = pd - 1; preW = 0;
        limGain = 1.0f; sceneAngle = 0.0f;
        juce::ignoreUnused (spec);
    }
    void reset()
    {
        for (auto& s : streams) s.reset();
        binaural.reset();
        for (auto& r : rev) r.reset();
        std::fill (pre.begin(), pre.end(), 0.0f);
    }

    // The bus order an output uses (audio.busOrder): headphones decode all 7 orders, the stereo
    // pair hears W and Y (3rd order is plenty), Ambisonics fits the order to the channels
    static int busOrder (const Settings& s, int resolvedMode, int numOut) noexcept
    {
        int o = std::clamp (s.order, 1, ambi::kMaxOrder);
        if (resolvedMode == mode::Ambisonics) o = std::min (o, std::max (1, ambi::orderFor (numOut)));
        else if (resolvedMode == mode::Stereo) o = std::min (o, 3);
        return o;
    }
    static int resolve (int m, int numOut) noexcept
    {
        if (m == mode::Auto) return numOut >= 4 ? mode::Ambisonics : mode::Binaural;
        return m;
    }

    // one engine block: in (mono, kBlock) -> out (numOut channels, kBlock)
    void process (const Settings& s, const float* in, float* const* out, int numOut) noexcept
    {
        const int md = resolve (s.mode, numOut);
        const int order = busOrder (s, md, numOut);
        const int nch = ambi::chFor (order);
        orderNow.store (order); modeNow.store (md);
        const float level = juce::Decibels::decibelsToGain (s.levelDb);

        // the kept sound
        if (! s.freeze)
        {
            auto wt = written.load();
            for (int i = 0; i < kBlock; ++i) memory[(size_t) ((wt + i) % memSize)] = in[i];
            written.store (wt + kBlock);
        }
        const auto wt = written.load();
        const int memLen = (int) std::clamp ((juce::int64) (s.memory * sr), (juce::int64) 1024, std::min (wt, (juce::int64) memSize - 32));

        for (int c = 0; c < nch; ++c) std::fill (bus[c].begin(), bus[c].end(), 0.0f);
        std::fill (send.begin(), send.end(), 0.0f);
        float* bp[ambi::kCh];
        for (int c = 0; c < ambi::kCh; ++c) bp[c] = bus[c].data();

        // the scene turns: by an angle, and steadily
        sceneAngle = std::fmod (sceneAngle + s.turnSpeed * (float) kBlock / (float) sr, 360.0f);
        const float yaw = (s.turnDeg + sceneAngle) * (float) kPi / 180.0f;
        for (int off = 0; off < kBlock; off += kStep)
            for (auto& st : streams)
                if (memLen > 1024 || wt > 0)
                    st.step (s, order, yaw, memory.data(), memSize, wt, memLen, bp, off, kStep, send.data(), level);

        // the room: one send, four reverbs from four directions (1st order), as the app
        if (s.reverb > 0.0f)
        {
            juce::Reverb::Parameters rp;
            rp.roomSize = std::clamp (0.55f + 0.43f * s.reverbTime, 0.0f, 0.98f);
            rp.damping = 0.45f; rp.wetLevel = 1.0f; rp.dryLevel = 0.0f; rp.width = 1.0f;
            for (auto& r : rev) r.setParameters (rp);
            float* r4[4];
            for (int k = 0; k < 4; ++k) r4[k] = revOut.data() + k * kBlock;
            for (int i = 0; i < kBlock; ++i)
            {
                const float x = send[(size_t) i] * s.reverb * 0.35f;
                pre[(size_t) preW] = x;
                auto tap = [&] (float ms) { return pre[(size_t) ((preW - (int) (ms * 0.001f * sr)) & preMask)]; };
                r4[0][i] = tap (11.0f); r4[1][i] = tap (18.7f); r4[2][i] = tap (26.4f); r4[3][i] = tap (34.1f);
                preW = (preW + 1) & preMask;
            }
            rev[0].processStereo (r4[0], r4[1], kBlock);
            rev[1].processStereo (r4[2], r4[3], kBlock);
            static const Vec3 dirs[4] = { Vec3 { 1, 1, 1 }.normalised(), Vec3 { 1, -1, -1 }.normalised(),
                                          Vec3 { -1, 1, -1 }.normalised(), Vec3 { -1, -1, 1 }.normalised() };
            for (int k = 0; k < 4; ++k)
            {
                const auto g = ambi::sh (dirs[k], 1);
                for (int c = 0; c < std::min (4, nch); ++c)
                    for (int i = 0; i < kBlock; ++i) bp[c][i] += g[(size_t) c] * 0.35f * r4[k][i];
            }
        }

        // out: the scene as it is, or decoded
        for (int c = 0; c < numOut; ++c) std::fill (out[c], out[c] + kBlock, 0.0f);
        int used = 0;
        if (md == mode::Ambisonics)
        {
            used = std::min (numOut, nch);
            for (int c = 0; c < used; ++c) std::copy (bp[c], bp[c] + kBlock, out[c]);
        }
        else if (md == mode::Binaural)
        {
            float l[kBlock], r[kBlock];
            binaural.process (bp, nch, l, r);
            if (numOut >= 2) { std::copy (l, l + kBlock, out[0]); std::copy (r, r + kBlock, out[1]); used = 2; }
            else if (numOut == 1) { for (int i = 0; i < kBlock; ++i) out[0][i] = 0.5f * (l[i] + r[i]); used = 1; }
        }
        else
        {
            const int layout = md == mode::Stereo ? 0 : std::clamp (s.layout, 0, speakers::kLayouts - 1);
            const int count = speakers::kCount[layout];
            const float* M = speakers::kMatrix + speakers::kOffset[layout * 7 + order - 1];
            used = std::min (numOut, count);
            for (int spk = 0; spk < used; ++spk)
                for (int c = 0; c < nch; ++c)
                {
                    const float g = M[spk * nch + c];
                    if (g == 0.0f) continue;
                    juce::FloatVectorOperations::addWithMultiply (out[spk], bp[c], g, kBlock);
                }
        }

        // a ceiling at -1 dBFS, one gain on every channel so the image never tilts
        const float ceiling = 0.891f, rel = std::exp (-1.0f / (0.15f * (float) sr));
        float pk = 0.0f;
        for (int i = 0; i < kBlock; ++i)
        {
            float m = 0.0f;
            for (int c = 0; c < used; ++c) m = std::max (m, std::abs (out[c][i]));
            const float want = m * limGain > ceiling ? ceiling / m : 1.0f;
            limGain = want < limGain ? want : 1.0f - (1.0f - limGain) * rel;
            limGain = std::min (limGain, want);
            for (int c = 0; c < used; ++c) out[c][i] *= limGain;
            pk = std::max (pk, m * limGain);
        }
        peak.store (std::max (pk, peak.load() * 0.85f));
    }

private:
    double sr = 48000.0;
    int memSize = 1;
    Binaural binaural;
    std::array<std::vector<float>, ambi::kCh> bus;
    std::vector<float> send, revOut, pre;
    int preMask = 0, preW = 0;
    juce::Reverb rev[2];
    float limGain = 1.0f, sceneAngle = 0.0f;
};
} // namespace sdg
