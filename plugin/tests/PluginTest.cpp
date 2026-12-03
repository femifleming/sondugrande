// Offline checks of the Sondugrande plug-in (not shipped).
//   PluginTest [folder]        runs every check; with a folder it also writes the renders there
//   PluginTest --shot f.png    a picture of the window
// Part of Sondugrande, a derivative of SoundGrain (Olivier Belanger), GPL version 3 or later.
#include "../Source/PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>
#include <cstdio>

using namespace sdg;

static int failures = 0;
static void check (bool ok, const char* what, const juce::String& detail = {})
{
    std::printf ("  [%s] %s %s\n", ok ? " ok " : "FAIL", what, detail.toRawUTF8());
    if (! ok) ++failures;
}
static constexpr double SR = 48000.0;
static constexpr int BLOCK = 512;

static void setParam (SondugrandeProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static std::unique_ptr<SondugrandeProcessor> make (int outCh)
{
    auto p = std::make_unique<SondugrandeProcessor>();
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (juce::AudioChannelSet::stereo());
    l.outputBuses.add (outCh == 2 ? juce::AudioChannelSet::stereo() : outCh == 64 ? juce::AudioChannelSet::ambisonic (7)
                                  : juce::AudioChannelSet::discreteChannels (outCh));
    if (! p->setBusesLayout (l)) std::printf ("layout refused\n");
    p->setRateAndBufferSizeDetails (SR, BLOCK);
    p->prepareToPlay (SR, BLOCK);
    return p;
}

// noise in (a steady, broadband sound for the grains), 'seconds' rendered; returns the output
static juce::AudioBuffer<float> render (SondugrandeProcessor& p, double seconds, double* cpu = nullptr)
{
    const int total = (int) (seconds * SR);
    const int ch = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    juce::AudioBuffer<float> out (p.getTotalNumOutputChannels(), total), buf (ch, BLOCK);
    juce::MidiBuffer midi;
    juce::Random r (3);
    double t = 0;
    for (int pos = 0; pos < total; pos += BLOCK)
    {
        const int n = std::min (BLOCK, total - pos);
        buf.setSize (ch, n, false, false, true);
        buf.clear();
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) buf.setSample (c, i, 0.5f * (r.nextFloat() * 2.0f - 1.0f));
        const auto t0 = std::chrono::steady_clock::now();
        p.processBlock (buf, midi);
        t += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        for (int c = 0; c < out.getNumChannels(); ++c) out.copyFrom (c, pos, buf, c, 0, n);
    }
    if (cpu) *cpu = t / seconds;
    return out;
}

static void writeWav (const juce::AudioBuffer<float>& b, const juce::File& f)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    auto opts = juce::AudioFormatWriterOptions().withSampleRate (SR).withNumChannels (b.getNumChannels()).withBitsPerSample (24);
    if (auto w = wav.createWriterFor (os, opts)) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    std::printf ("  wrote %s\n", f.getFullPathName().toRawUTF8());
}

// the direction a stretch of first-order Ambisonics comes from (the W-weighted intensity), degrees to the left
static double azimuthOf (const juce::AudioBuffer<float>& b, int from, int to)
{
    double y = 0, x = 0;
    for (int i = from; i < to; ++i) { y += (double) b.getSample (0, i) * b.getSample (1, i); x += (double) b.getSample (0, i) * b.getSample (3, i); }
    return std::atan2 (y, x) * 180.0 / kPi;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2 && juce::String (argv[1]) == "--shot")
    {
        // the window, for the docs: three trajectories after a few seconds of sound
        auto p = make (2);
        p->edit ([] (SondugrandeProcessor::Trajectories& t)
        {
            t[1].pts = shapes::line ({ 120.0f, 820.0f, -150.0f }, { 880.0f, 180.0f, 300.0f }, kMaxPoints);
            t[2].pts = shapes::circle ({ 330.0f, 280.0f, 220.0f }, 140.0f, kMaxPoints); t[2].speedMs = 15.0f;
        });
        render (*p, 3.0);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        ed->setVisible (true);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File out (argv[2]);
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("wrote %s\n", out.getFullPathName().toRawUTF8());
        return 0;
    }
    const juce::File dir = argc > 1 ? juce::File (argv[1]) : juce::File();

    std::printf ("the outputs and the order\n");
    {
        auto p64 = make (64); render (*p64, 0.3);
        check (p64->engine.orderNow.load() == 7 && p64->engine.modeNow.load() == mode::Ambisonics, "64 channels: 7th-order Ambisonics by default",
               "order " + juce::String (p64->engine.orderNow.load()));
        auto p16 = make (16); render (*p16, 0.3);
        check (p16->engine.orderNow.load() == 3, "16 channels: 3rd order fits", "order " + juce::String (p16->engine.orderNow.load()));
        auto p2 = make (2); render (*p2, 0.3);
        check (p2->engine.modeNow.load() == mode::Binaural && p2->engine.orderNow.load() == 7, "2 channels: headphones, decoding all 7 orders");
        check (p2->getLatencySamples() == kBlock, "latency reported", juce::String (p2->getLatencySamples()) + " samples");
    }

    std::printf ("the headphone decoder\n");
    {
        Binaural b; b.prepare (binaural::kRate);
        std::vector<std::vector<float>> bus (64, std::vector<float> (kBlock, 0.0f));
        bus[0][0] = 1.0f;   // an impulse in W
        const float* ptr[64]; for (int c = 0; c < 64; ++c) ptr[c] = bus[(size_t) c].data();
        float l[kBlock], r[kBlock];
        b.process (ptr, 64, l, r);
        double err = 0;
        for (int i = 0; i < binaural::kTaps; ++i) err = std::max (err, (double) std::abs (l[i] - binaural::kFilters[0][i]));
        check (err < 1.0e-4, "an impulse in W comes out as the omni filter (fast convolution scaled right)", "worst error " + juce::String (err, 7));
    }

    std::printf ("a source moving along a drawn path\n");
    {
        // a line drawn across the room in front of you, from your left to your right, at ear height
        auto line = shapes::line ({ 60.0f, 300.0f, 0.0f }, { 940.0f, 300.0f, 0.0f }, kMaxPoints);
        auto setUp = [&] (SondugrandeProcessor& p)
        {
            p.edit ([&] (SondugrandeProcessor::Trajectories& t) { for (auto& x : t) x = {}; t[0].pts = line; t[0].speedMs = 10.0f; });
            setParam (p, "ypitch", 0.0f);   // the pitch steady, so the place is what changes
            setParam (p, "doppler", 0.0f);
        };
        const double dur = (double) line.size() * 0.010;   // one pass
        auto p = make (64); setUp (*p);
        auto b = render (*p, dur + 1.0);
        const int lat = kBlock, step = (int) (SR * dur / 8.0);
        double first = 0, last = 0; int down = 0;
        double prev = 1.0e9;
        juce::String path;
        for (int k = 0; k < 8; ++k)
        {
            const int from = lat + k * step + step / 4, to = lat + (k + 1) * step - step / 4;
            const double az = azimuthOf (b, from, to);
            path << juce::String (juce::roundToInt (az)) << " ";
            if (k == 0) first = az;
            last = az;
            if (az < prev) ++down;
            prev = az;
        }
        check (first > 45 && last < -45 && down >= 6, "the sound goes from your left to your right along the line", "azimuth " + path);
        // and the higher orders follow it: the 7th-order sectoral pair carries energy
        double hi = 0, w = 0;
        for (int i = lat; i < b.getNumSamples(); ++i) { hi += (double) b.getSample (63, i) * b.getSample (63, i) + (double) b.getSample (49, i) * b.getSample (49, i); w += (double) b.getSample (0, i) * b.getSample (0, i); }
        check (hi > 0.01 * w, "7th order in use (ACN 49 and 63 carry the moving source)", juce::String (10.0 * std::log10 (hi / std::max (w, 1e-30)), 1) + " dB re W");
        bool finite = true; float pk = 0;
        for (int c = 0; c < b.getNumChannels(); ++c) { pk = std::max (pk, b.getMagnitude (c, 0, b.getNumSamples())); for (int i = 0; i < b.getNumSamples(); ++i) finite &= std::isfinite (b.getSample (c, i)); }
        check (finite && pk <= 0.8915f, "finite, never above -1 dBFS", "peak " + juce::String (juce::Decibels::gainToDecibels (pk), 1) + " dBFS");
        if (dir != juce::File()) { dir.createDirectory(); writeWav (b, dir.getChildFile ("sondugrande-plugin-line-ambix7.wav")); }

        auto h = make (2); setUp (*h);
        auto hb = render (*h, dur + 1.0);
        auto rms = [&] (int c, int from, int to) { double e = 0; for (int i = from; i < to; ++i) e += (double) hb.getSample (c, i) * hb.getSample (c, i); return std::sqrt (e / (to - from)); };
        const int q = (int) (SR * dur / 6.0);
        const double l0 = rms (0, lat + q / 2, lat + q), r0 = rms (1, lat + q / 2, lat + q);
        const double l1 = rms (0, lat + 5 * q, lat + 6 * q - q / 2), r1 = rms (1, lat + 5 * q, lat + 6 * q - q / 2);
        check (l0 > 1.5 * r0 && r1 > 1.5 * l1, "on headphones: left ear first, right ear at the end",
               "start L/R " + juce::String (l0 / r0, 2) + ", end R/L " + juce::String (r1 / l1, 2));
        if (dir != juce::File()) writeWav (hb, dir.getChildFile ("sondugrande-plugin-line-binaural.wav"));
    }

    std::printf ("the drawings are saved with the session\n");
    {
        auto a = make (2);
        auto c = shapes::circle ({ 400.0f, 600.0f, 120.0f }, 150.0f, kMaxPoints);
        a->edit ([&] (SondugrandeProcessor::Trajectories& t) { t[3].pts = c; t[3].speedMs = 40.0f; t[3].active = false; });
        juce::MemoryBlock mb; a->getStateInformation (mb);
        auto b = make (2); b->setStateInformation (mb.getData(), (int) mb.getSize());
        const auto t = b->snapshot();
        check (t[3].pts.size() == c.size() && std::abs (t[3].pts[10].z - 120.0f) < 1e-3f && t[3].speedMs == 40.0f && ! t[3].active,
               "a trajectory comes back point for point", juce::String ((int) t[3].pts.size()) + " points");
    }

    std::printf ("what it costs (16 trajectories, every one moving)\n");
    for (int outs : { 64, 2, 8 })
    {
        auto p = make (outs);
        if (outs == 8) setParam (*p, "output", (float) mode::Speakers);
        p->edit ([] (SondugrandeProcessor::Trajectories& t)
        {
            for (int k = 0; k < kMaxStreams; ++k)
            {
                t[(size_t) k].pts = shapes::circle ({ 200.0f + 40.0f * k, 300.0f + 25.0f * k, -200.0f + 25.0f * k }, 60.0f + 10.0f * k, kMaxPoints);
                t[(size_t) k].speedMs = 10.0f + 3.0f * k;
            }
        });
        double cpu = 0;
        auto b = render (*p, 10.0, &cpu);
        bool finite = true;
        for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) finite &= std::isfinite (b.getSample (c, i));
        const char* what = outs == 64 ? "7th-order Ambisonics out (64 channels)" : outs == 2 ? "headphones (7th order decoded)" : "Octagon loudspeakers (7th order AllRAD)";
        check (finite, what, juce::String (cpu * 100.0, 1) + " % of one core");
    }

    std::printf (failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
