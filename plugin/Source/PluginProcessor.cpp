#include "PluginProcessor.h"
#include "PluginEditor.h"
#if SONDUGRANDE_HAS_CLAP
 #include <clap-juce-extensions/clap-juce-extensions.h>
#endif

using namespace juce;

namespace
{
// a float parameter that reads its own text back (a host typing a value, CLAP's text-to-value)
struct Readable : AudioParameterFloat
{
    using AudioParameterFloat::AudioParameterFloat;
    float getValueForText (const String& text) const override
    {
        const AudioProcessorParameter& self = *this;
        auto lead = [] (const String& s) { const auto t = s.trim(); return t.substring (jmax (0, t.indexOfAnyOf ("-0123456789."))).getDoubleValue(); };
        const auto typed = text.trim();
        const double want = lead (typed);
        // the number as written, in the parameter's own units (or a percentage of them)
        for (double cand : { want, want / 100.0 })
        {
            const auto& r = getNormalisableRange();
            if (cand < r.start || cand > r.end) continue;
            const float v = convertTo0to1 ((float) cand);
            if (self.getText (v, 256) == typed) return v;
        }
        float best = self.getValue(); double err = 1.0e300;
        for (int i = 0; i <= 2000; ++i)
        {
            const float v = (float) i / 2000.0f;
            const auto shown = self.getText (v, 256);
            if (shown == typed) return v;
            const double e = std::abs (lead (shown) - want);
            if (e < err) { err = e; best = v; }
        }
        // then finer, round the nearest: a skewed range rounds its text in steps finer than the search's
        const float centre = best;
        for (int i = -1000; i <= 1000; ++i)
        {
            const float v = jlimit (0.0f, 1.0f, centre + (float) i / 1000.0f / 2000.0f);
            const auto shown = self.getText (v, 256);
            if (shown == typed) return v;
            const double e = std::abs (lead (shown) - want);
            if (e < err) { err = e; best = v; }
        }
        return best;
    }
};
AudioParameterFloatAttributes fmt (std::function<String (float)> f)
{
    return AudioParameterFloatAttributes().withStringFromValueFunction ([f] (float v, int) { return f (v); });
}
String pct (float v) { return String (roundToInt (v * 100.0f)) + " %"; }
} // namespace

AudioProcessorValueTreeState::ParameterLayout SondugrandeProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto F = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, std::function<String (float)> f)
    { p.push_back (std::make_unique<Readable> (ParameterID { id, 1 }, name, r, def, fmt (f))); };
    auto C = [&] (const char* id, const char* name, StringArray items, int def)
    { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto B = [&] (const char* id, const char* name, bool def)
    { p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto unit = NormalisableRange<float> (0.0f, 1.0f);

    StringArray modes; for (auto* m : sdg::kModeName) modes.add (m);
    C ("output", "Output", modes, sdg::mode::Auto);
    C ("order", "Ambisonic order", { "1st", "2nd", "3rd", "4th", "5th", "6th", "7th" }, 6);   // 7th: as high as the output allows
    StringArray layouts; for (auto* n : sdg::speakers::kName) layouts.add (n);
    C ("layout", "Loudspeaker layout", layouts, 6);   // Octagon, the app's default
    { NormalisableRange<float> r (1.0f, 20.0f); F ("memory", "Sound length", r, 8.0f, [] (float v) { return String (v, 1) + " s"; }); }
    B ("freeze", "Freeze", false);
    { NormalisableRange<float> r (1.0f, 200.0f); r.setSkewForCentre (32.0f); F ("density", "Density of grains", r, 32.0f, [] (float v) { return String (v, 1) + " /s"; }); }
    { NormalisableRange<float> r (10.0f, 1000.0f); r.setSkewForCentre (200.0f); F ("dur", "Grain duration", r, 200.0f, [] (float v) { return String (roundToInt (v)) + " ms"; }); }
    F ("transpose", "Transposition", NormalisableRange<float> (-24.0f, 24.0f), 0.0f, [] (float v) { return String (v, 2) + " st"; });
    F ("posrand", "Position random", NormalisableRange<float> (0.0f, 0.5f), 0.0f, pct);
    F ("durrand", "Duration random", NormalisableRange<float> (0.0f, 1.0f), 0.0f, pct);
    F ("pitrand", "Transposition random", NormalisableRange<float> (0.0f, 1.0f), 0.0f, [] (float v) { return String (v, 2) + " oct"; });
    B ("ypitch", "Y: transposition", true);
    F ("ypitmin", "Y transposition min", NormalisableRange<float> (0.0f, 2.0f), 0.0f, [] (float v) { return String (v, 2) + "x"; });
    F ("ypitmax", "Y transposition max", NormalisableRange<float> (0.0f, 2.0f), 1.0f, [] (float v) { return String (v, 2) + "x"; });
    { NormalisableRange<float> r (1.0f, 50.0f); r.setSkewForCentre (5.0f); F ("room", "Room size", r, 5.0f, [] (float v) { return String (v, 1) + " m"; }); }
    F ("rolloff", "Rolloff", NormalisableRange<float> (0.0f, 2.0f), 1.0f, [] (float v) { return String (v, 2); });
    F ("air", "Air", unit, 0.5f, pct);
    F ("doppler", "Doppler", unit, 1.0f, pct);
    F ("spread", "Source spread", unit, 0.0f, pct);
    F ("scatter", "Grain scatter", NormalisableRange<float> (0.0f, 90.0f), 0.0f, [] (float v) { return String (roundToInt (v)) + " deg"; });
    F ("reverb", "Room reverb", unit, 0.0f, pct);
    F ("revtime", "Reverb time", unit, 0.6f, pct);
    F ("turn", "Scene turn", NormalisableRange<float> (-180.0f, 180.0f), 0.0f, [] (float v) { return String (roundToInt (v)) + " deg"; });
    F ("turnspeed", "Turn speed", NormalisableRange<float> (-90.0f, 90.0f), 0.0f, [] (float v) { return String (v, 1) + " deg/s"; });
    F ("level", "Global amplitude", NormalisableRange<float> (-60.0f, 18.0f), -3.0f, [] (float v) { return String (v, 1) + " dB"; });
    return { p.begin(), p.end() };
}

// Out: 7th-order Ambisonics (64 channels) wherever the host can take it (VST3, CLAP), stereo in the
// desktop app. The OUTPUT setting (Auto: Ambisonics on 4 or more channels, headphones on 2) and the
// order fit whatever the track gives.
AudioProcessor::BusesProperties SondugrandeProcessor::buses()
{
    const auto t = PluginHostType::getPluginLoadedAs();
   #if SONDUGRANDE_HAS_CLAP
    const bool clap = clap_juce_extensions::clap_properties::building_clap;
   #else
    const bool clap = false;
   #endif
    const bool wide = clap || t == wrapperType_VST3;
    return BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                            .withOutput ("Output", wide ? AudioChannelSet::ambisonic (7) : AudioChannelSet::stereo(), true);
}

SondugrandeProcessor::SondugrandeProcessor()
    : AudioProcessor (buses()), apvts (*this, nullptr, "SONDUGRANDE", createLayout())
{
    // something to hear straight away: one circle round the listener, as a first drawing
    trajectories[0].pts = sdg::shapes::circle ({ 500.0f, 500.0f, 0.0f }, 300.0f, sdg::kMaxPoints);
}

bool SondugrandeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (! (in.isDisabled() || in == AudioChannelSet::mono() || in == AudioChannelSet::stereo())) return false;
    return out.size() >= 1 && out.size() <= sdg::ambi::kCh;   // any width: the output stage fits it
}

void SondugrandeProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    engine.prepare (sr);
    fifoIn.assign ((size_t) sdg::kBlock, 0.0f);
    for (auto& f : fifoOut) f.assign ((size_t) sdg::kBlock, 0.0f);
    fifoPos = 0;
    trajSeen = 0;
    setLatencySamples (sdg::kBlock);
}

sdg::Settings SondugrandeProcessor::readSettings() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    sdg::Settings s;
    s.mode = (int) v ("output"); s.order = 1 + (int) v ("order"); s.layout = (int) v ("layout");
    s.memory = v ("memory"); s.freeze = v ("freeze") > 0.5f;
    s.density = v ("density"); s.durMs = v ("dur"); s.transpose = v ("transpose");
    s.posRand = v ("posrand"); s.durRand = v ("durrand"); s.pitRand = v ("pitrand");
    s.yPitch = v ("ypitch") > 0.5f; s.yPitMin = v ("ypitmin"); s.yPitMax = v ("ypitmax");
    s.roomM = v ("room"); s.rolloff = v ("rolloff"); s.air = v ("air"); s.doppler = v ("doppler");
    s.spread = v ("spread"); s.scatterDeg = v ("scatter"); s.reverb = v ("reverb"); s.reverbTime = v ("revtime");
    s.turnDeg = v ("turn"); s.turnSpeed = v ("turnspeed"); s.levelDb = v ("level");
    return s;
}

void SondugrandeProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels(), numOut = std::min (getTotalNumOutputChannels(), sdg::ambi::kCh);
    numOutNow.store (numOut);

    // new drawings: copy them in (never waiting for the window: next block if it is busy)
    const int ver = trajVersion.load();
    if (ver != trajSeen)
    {
        const SpinLock::ScopedTryLockType sl (trajLock);
        if (sl.isLocked())
        {
            for (int k = 0; k < sdg::kMaxStreams; ++k)
            {
                auto& dst = engine.streams[k].traj;
                const auto& src = trajectories[(size_t) k];
                const bool reshaped = dst.pts.size() != src.pts.size();
                dst.pts.assign (src.pts.begin(), src.pts.begin() + (long) std::min (src.pts.size(), (size_t) sdg::kMaxPoints));
                dst.active = src.active; dst.speedMs = src.speedMs; dst.step = src.step;
                if (reshaped) engine.streams[k].restart();
            }
            trajSeen = ver;
        }
    }

    const auto s = readSettings();
    float* outs[sdg::ambi::kCh] {};
    for (int c = 0; c < numOut; ++c) outs[c] = fifoOut[(size_t) c].data();
    for (int i = 0; i < n;)
    {
        const int m = std::min (n - i, sdg::kBlock - fifoPos);
        for (int j = 0; j < m; ++j)
        {
            float x = 0.0f;
            for (int c = 0; c < numIn; ++c) x += buffer.getSample (c, i + j);
            fifoIn[(size_t) (fifoPos + j)] = numIn > 0 ? x / (float) numIn : 0.0f;
        }
        for (int c = 0; c < numOut; ++c) FloatVectorOperations::copy (buffer.getWritePointer (c) + i, fifoOut[(size_t) c].data() + fifoPos, m);
        fifoPos += m; i += m;
        if (fifoPos == sdg::kBlock)
        {
            engine.process (s, fifoIn.data(), outs, numOut);
            fifoPos = 0;
        }
    }
    for (int c = numOut; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
}

void SondugrandeProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    ValueTree tr ("TRAJECTORIES");
    for (const auto& t : snapshot())
    {
        ValueTree e ("T");
        e.setProperty ("active", t.active, nullptr);
        e.setProperty ("speed", t.speedMs, nullptr);
        e.setProperty ("step", t.step, nullptr);
        MemoryBlock mb (t.pts.data(), t.pts.size() * sizeof (sdg::Vec3));
        e.setProperty ("points", mb.toBase64Encoding(), nullptr);
        tr.appendChild (e, nullptr);
    }
    state.removeChild (state.getChildWithName ("TRAJECTORIES"), nullptr);
    state.appendChild (tr, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void SondugrandeProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto tree = ValueTree::fromXml (*xml);
    if (! tree.isValid() || ! tree.hasType ("SONDUGRANDE")) return;
    auto tr = tree.getChildWithName ("TRAJECTORIES");
    if (tr.isValid())
    {
        edit ([&] (Trajectories& all)
        {
            for (int k = 0; k < sdg::kMaxStreams; ++k)
            {
                auto& t = all[(size_t) k];
                t = {};
                auto e = tr.getChild (k);
                if (! e.isValid()) continue;
                t.active = (bool) e.getProperty ("active", true);
                t.speedMs = (float) e.getProperty ("speed", 25.0f);
                t.step = (int) e.getProperty ("step", 1);
                MemoryBlock mb;
                if (mb.fromBase64Encoding (e.getProperty ("points").toString()))
                {
                    const auto count = std::min ((size_t) sdg::kMaxPoints, mb.getSize() / sizeof (sdg::Vec3));
                    auto* p = static_cast<const sdg::Vec3*> (mb.getData());
                    t.pts.assign (p, p + count);
                    for (auto& q : t.pts)
                        q = std::isfinite (q.x) && std::isfinite (q.y) && std::isfinite (q.z) ? sdg::space::clipCanvas (q) : sdg::Vec3 { 500, 500, 0 };
                }
            }
        });
        tree.removeChild (tr, nullptr);
    }
    apvts.replaceState (tree);
}

AudioProcessorEditor* SondugrandeProcessor::createEditor() { return new SondugrandeEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SondugrandeProcessor(); }
