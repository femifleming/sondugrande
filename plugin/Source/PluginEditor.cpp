#include "PluginEditor.h"

using namespace juce;
using namespace sdg;

namespace
{
const Colour kBack (0xff1e1e1e), kPanel (0xff262626), kLine (0xff5a5a5a), kText (0xffe6e6e6), kDim (0xff9a9a9a),
             kRed (0xffb3261e), kBall (0xff2030ff), kWave (0xff8a8a8a);
// SoundGrain's trajectory colours (warm, one per trajectory)
const uint32_t kTrajColours[] = { 0xffd2552d, 0xffe0882e, 0xffc8a030, 0xffd06a4a, 0xffb85c2c, 0xffe3a24a, 0xffc04838, 0xffd9933a,
                                  0xffcf6e2c, 0xffb7802e, 0xffe07656, 0xffc99a52, 0xffbd5a40, 0xffdc8c44, 0xffc4723a, 0xffd8a868 };
Colour trajColour (int k) { return Colour (kTrajColours[k % 16]); }
}

// =============================================================================================
ui::Look::Look()
{
    setColour (ResizableWindow::backgroundColourId, kBack);
    setColour (Label::textColourId, kText);
    setColour (TextButton::buttonColourId, Colour (0xff3a3a3a));
    setColour (TextButton::buttonOnColourId, kRed);
    setColour (TextButton::textColourOffId, kText);
    setColour (TextButton::textColourOnId, Colours::white);
    setColour (ComboBox::backgroundColourId, Colour (0xff333333));
    setColour (ComboBox::outlineColourId, Colour (0xff444444));
    setColour (ComboBox::textColourId, kText);
    setColour (ComboBox::arrowColourId, kText);
    setColour (PopupMenu::backgroundColourId, Colour (0xff2c2c2c));
    setColour (PopupMenu::textColourId, kText);
    setColour (PopupMenu::highlightedBackgroundColourId, kRed);
    setColour (ToggleButton::textColourId, kText);
    setColour (ToggleButton::tickColourId, kText);
    setColour (ToggleButton::tickDisabledColourId, kDim);
}

void ui::Look::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle, Slider& s)
{
    // the app's bar: a rounded lilac-grey track, the value on a lighter thumb
    auto r = Rectangle<float> ((float) x, (float) y + h * 0.5f - 7.0f, (float) w, 14.0f);
    g.setGradientFill (ColourGradient (Colour (0xff8d92b8), r.getX(), r.getY(), Colour (0xff5d6188), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (Colour (0xffc8cadc));
    g.fillRoundedRectangle (r.withWidth (std::max (0.0f, pos - r.getX())).reduced (0, 4).translated (0, 0), 3.0f);
    const float tw = 54.0f;
    auto t = Rectangle<float> (jlimit (r.getX(), r.getRight() - tw, pos - tw * 0.5f), r.getY() - 2.0f, tw, r.getHeight() + 4.0f);
    g.setGradientFill (ColourGradient (Colour (0xffe8e9f2), t.getX(), t.getY(), Colour (0xffa9acc4), t.getX(), t.getBottom(), false));
    g.fillRoundedRectangle (t, 4.0f);
    g.setColour (Colour (0xff222433));
    g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 10.5f, Font::plain));
    g.drawText (s.getTextFromValue (s.getValue()).upToFirstOccurrenceOf (" ", false, false), t, Justification::centred);
}

void ui::Look::drawButtonBackground (Graphics& g, Button& b, const Colour& c, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto col = b.getToggleState() ? kRed : c;
    if (over) col = col.brighter (0.08f);
    if (down) col = col.darker (0.1f);
    g.setColour (col);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (Colour (0xff4a4a4a));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
}

// =============================================================================================
ui::Room::Room (SondugrandeProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
}

void ui::Room::resized() { cam.width = (float) getWidth(); cam.height = (float) getHeight(); }

Point<float> ui::Room::toScreen (Vec3 c, bool& ok) const
{
    float x, y;
    ok = cam.project (space::canvasToRoom (c), x, y);
    return { x, y };
}

bool ui::Room::canvasAt (Point<float> p, Vec3& out) const
{
    Vec3 o, d, hit;
    cam.ray (p.x, p.y, o, d);
    bool ok;
    if (cam.view == space::Camera::Front) ok = space::rayPlane (o, d, { 0, 0, 0 }, { 0, 1, 0 }, hit);          // the view plane through you
    else if (cam.view == space::Camera::Side) ok = space::rayPlane (o, d, { 0, 0, 0 }, { 1, 0, 0 }, hit);
    else ok = space::rayPlane (o, d, { 0, 0, penZ / space::kHalf }, { 0, 0, 1 }, hit);                         // the floor at the pen's height
    if (! ok) return false;
    out = space::clipCanvas (space::roomToCanvas (hit));
    return true;
}

int ui::Room::hitLabel (Point<float> p) const
{
    const auto all = proc.snapshot();
    for (int k = 0; k < kMaxStreams; ++k)
    {
        if (all[(size_t) k].pts.empty()) continue;
        bool ok;
        const auto s = toScreen (all[(size_t) k].pts.front(), ok);
        if (ok && s.getDistanceFrom (p) < 11.0f) return k;
    }
    return -1;
}

void ui::Room::paint (Graphics& g)
{
    g.fillAll (kBack);
    auto seg = [&] (Vec3 a, Vec3 b, Colour c, float w)   // room coordinates
    {
        float ax, ay, bx, by;
        if (cam.project (a, ax, ay) && cam.project (b, bx, by)) { g.setColour (c); g.drawLine (ax, ay, bx, by, w); }
    };
    // the room: a cube round the loudspeaker sphere, the sphere's three great circles, the floor
    const Colour box = kLine.withAlpha (0.55f);
    for (int a = 0; a < 2; ++a)
        for (int b = 0; b < 2; ++b)
        {
            const float u = a ? 1.0f : -1.0f, v = b ? 1.0f : -1.0f;
            seg ({ -1, u, v }, { 1, u, v }, box, 1.0f); seg ({ u, -1, v }, { u, 1, v }, box, 1.0f); seg ({ u, v, -1 }, { u, v, 1 }, box, 1.0f);
        }
    const Colour ring = kLine.withAlpha (0.35f);
    for (int i = 0; i < 96; ++i)
    {
        const float a0 = (float) (2 * kPi * i / 96), a1 = (float) (2 * kPi * (i + 1) / 96);
        seg ({ std::cos (a0), std::sin (a0), 0 }, { std::cos (a1), std::sin (a1), 0 }, ring, 1.0f);
        seg ({ std::cos (a0), 0, std::sin (a0) }, { std::cos (a1), 0, std::sin (a1) }, ring, 1.0f);
        seg ({ 0, std::cos (a0), std::sin (a0) }, { 0, std::cos (a1), std::sin (a1) }, ring, 1.0f);
    }
    const Colour floor = Colours::white.withAlpha (0.55f);
    seg ({ -1, -1, 0 }, { 1, -1, 0 }, floor, 1.2f); seg ({ 1, -1, 0 }, { 1, 1, 0 }, floor, 1.2f);
    seg ({ 1, 1, 0 }, { -1, 1, 0 }, floor, 1.2f); seg ({ -1, 1, 0 }, { -1, -1, 0 }, floor, 1.2f);

    // the kept sound on the floor, left to right as SoundGrain draws it
    {
        const auto& mem = proc.engine.memory;
        const auto wt = proc.engine.written.load();
        const auto s = proc.readSettings();
        const int len = (int) std::min ((juce::int64) (s.memory * (mem.size() / 20.0)), wt);
        if (len > 0 && ! mem.empty())
        {
            const int bins = 220, size = (int) mem.size();
            for (int b = 0; b < bins; ++b)
            {
                float pk = 0.0f;
                const juce::int64 from = wt - len + (juce::int64) b * len / bins, to = wt - len + (juce::int64) (b + 1) * len / bins;
                for (auto i = from; i < to; i += 8) pk = std::max (pk, std::abs (mem[(size_t) (((i % size) + size) % size)]));
                const float x = -1.0f + 2.0f * ((float) b + 0.5f) / (float) bins, a = std::min (1.0f, pk) * 0.9f;
                seg ({ x, -a, 0 }, { x, a, 0 }, kWave.withAlpha (0.6f), 2.0f);
            }
        }
    }
    // you, facing the front
    seg ({ -0.05f, -0.04f, 0 }, { 0, 0.07f, 0 }, Colours::white, 1.2f); seg ({ 0.05f, -0.04f, 0 }, { 0, 0.07f, 0 }, Colours::white, 1.2f);
    seg ({ -0.05f, -0.04f, 0 }, { 0.05f, -0.04f, 0 }, Colours::white, 1.2f);

    // the trajectories: the line, threads down to the floor, the numbered square, the ball
    const auto all = proc.snapshot();
    for (int k = 0; k < kMaxStreams; ++k)
    {
        const auto& t = all[(size_t) k];
        if (t.pts.empty()) continue;
        const Colour c = trajColour (k).withAlpha (t.active ? 1.0f : 0.35f);
        Path path;
        bool started = false;
        const size_t stride = std::max<size_t> (1, t.pts.size() / 1500);
        for (size_t i = 0; i < t.pts.size(); i += stride)
        {
            bool ok;
            const auto s = toScreen (t.pts[i], ok);
            if (! ok) { started = false; continue; }
            if (! started) { path.startNewSubPath (s); started = true; } else path.lineTo (s);
            if (i % 40 == 0 && std::abs (t.pts[i].z) > 1.0f)
                seg (space::canvasToRoom (t.pts[i]), space::canvasToRoom ({ t.pts[i].x, t.pts[i].y, 0 }), c.withAlpha (0.25f), 0.8f);
        }
        g.setColour (c);
        g.strokePath (path, PathStrokeType (k == selected ? 2.6f : 1.8f));
        bool ok;
        const auto l = toScreen (t.pts.front(), ok);
        if (ok)
        {
            auto r = Rectangle<float> (18, 18).withCentre (l);
            g.setColour (c); g.fillRoundedRectangle (r, 2.0f);
            if (k == selected) { g.setColour (Colours::white); g.drawRoundedRectangle (r.expanded (1.5f), 2.0f, 1.5f); }
            g.setColour (Colours::black); g.setFont (FontOptions (11.0f));
            g.drawText (String (k + 1), r, Justification::centred);
        }
        auto& st = proc.engine.streams[k];
        if (st.playing.load())
        {
            const auto b = toScreen ({ st.nowX.load(), st.nowY.load(), st.nowZ.load() }, ok);
            if (ok) { g.setColour (kBall); g.fillRect (Rectangle<float> (12, 12).withCentre (b)); }
        }
    }
    // the stroke being drawn
    if (drag == Drawing && ! stroke.empty())
    {
        Path p; bool started = false;
        for (auto& q : stroke) { bool ok; auto s = toScreen (q, ok); if (! ok) continue; if (! started) { p.startNewSubPath (s); started = true; } else p.lineTo (s); }
        g.setColour (Colours::white.withAlpha (0.8f));
        g.strokePath (p, PathStrokeType (1.5f));
    }
    g.setColour (kDim);
    g.setFont (FontOptions (12.0f));
    g.drawText ("pen height " + String (penZ / space::kHalf, 2) + "  (Cmd/Ctrl-drag or wheel to lift; right-drag turns the 3D view)",
                getLocalBounds().removeFromBottom (22).reduced (8, 0), Justification::centredLeft);
}

void ui::Room::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    lastMouse = e.position;
    if (e.mods.isPopupMenu() || e.mods.isAltDown()) { drag = Orbit; return; }
    const int hit = hitLabel (e.position);
    if (hit >= 0)
    {
        selected = hit; target = hit; drag = Moving;
        canvasAt (e.position, lastCanvas);
        if (changed) changed();
        repaint();
        return;
    }
    Vec3 c;
    if (! canvasAt (e.position, c)) { drag = None; return; }
    drag = Drawing; start = c; stroke = { c };
}

void ui::Room::mouseDrag (const MouseEvent& e)
{
    const auto d = e.position - lastMouse;
    lastMouse = e.position;
    if (drag == Orbit)
    {
        if (cam.view == space::Camera::ThreeD)
        {
            cam.yaw -= d.x * 0.008f;
            cam.pitch = jlimit ((float) (-89 * kPi / 180), (float) (89 * kPi / 180), cam.pitch + d.y * 0.008f);
        }
        repaint();
        return;
    }
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        penZ = jlimit (-space::kHeight, space::kHeight, penZ - d.y * 2.0f);   // lift the pen straight up or down
        if (drag == Drawing && ! stroke.empty()) { auto q = stroke.back(); q.z = penZ; shapes::fillTo (stroke, q, kMaxPoints); }
        repaint();
        return;
    }
    Vec3 c;
    if (! canvasAt (e.position, c)) return;
    if (drag == Moving && target >= 0)
    {
        const Vec3 delta = c - lastCanvas;
        lastCanvas = c;
        proc.edit ([&] (SondugrandeProcessor::Trajectories& all)
        {
            for (auto& q : all[(size_t) target].pts) q = space::clipCanvas (q + delta);
        });
    }
    else if (drag == Drawing)
    {
        if (shape == 0) shapes::fillTo (stroke, c, kMaxPoints);
        else if (shape == 1) stroke = shapes::circle (start, (c - start).length(), kMaxPoints);
        else stroke = shapes::line (start, c, kMaxPoints);
    }
    repaint();
}

void ui::Room::mouseUp (const MouseEvent&)
{
    if (drag == Drawing && stroke.size() > 2)
    {
        // into the selected slot if it is free, else the first free one, else over the selected one
        const auto all = proc.snapshot();
        int slot = all[(size_t) selected].pts.empty() ? selected : -1;
        for (int k = 0; k < kMaxStreams && slot < 0; ++k) if (all[(size_t) k].pts.empty()) slot = k;
        if (slot < 0) slot = selected;
        const float speed = newSpeed;
        proc.edit ([&] (SondugrandeProcessor::Trajectories& t) { t[(size_t) slot] = {}; t[(size_t) slot].pts = stroke; t[(size_t) slot].speedMs = speed; });
        selected = slot;
        if (changed) changed();
    }
    stroke.clear();
    drag = None; target = -1;
    repaint();
}

void ui::Room::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (e.mods.isCommandDown() || e.mods.isCtrlDown() || drag == Drawing)
        penZ = jlimit (-space::kHeight, space::kHeight, penZ + w.deltaY * 120.0f);
    else
        cam.zoom = jlimit (0.3f, 12.0f, cam.zoom * std::pow (1.12f, w.deltaY * 4.0f));
    repaint();
}

bool ui::Room::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { deleteSelected(); return true; }
    return false;
}

void ui::Room::deleteSelected()
{
    const int s = selected;
    proc.edit ([s] (SondugrandeProcessor::Trajectories& t) { t[(size_t) s] = {}; });
    repaint();
}

void ui::Room::clearAll()
{
    proc.edit ([] (SondugrandeProcessor::Trajectories& t) { for (auto& x : t) x = {}; });
    selected = 0;
    repaint();
}

// =============================================================================================
SondugrandeEditor::SondugrandeEditor (SondugrandeProcessor& p) : AudioProcessorEditor (p), proc (p), room (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (room);
    const char* views[4] = { "3D", "Top", "Front", "Side" };
    for (int i = 0; i < 4; ++i)
    {
        viewButtons[i].setButtonText (views[i]);
        viewButtons[i].onClick = [this, i] { selectView (i); };
        addAndMakeVisible (viewButtons[i]);
    }
    const char* shapes[3] = { "Free", "Circle", "Line" };
    for (int i = 0; i < 3; ++i)
    {
        shapeButtons[i].setButtonText (shapes[i]);
        shapeButtons[i].onClick = [this, i] { selectShape (i); };
        addAndMakeVisible (shapeButtons[i]);
    }
    selectView (0); selectShape (0);
    clearButton.onClick = [this] { room.clearAll(); };
    deleteButton.onClick = [this] { room.deleteSelected(); };
    addAndMakeVisible (clearButton); addAndMakeVisible (deleteButton);

    title.setText ("Trajectories", dontSendNotification);
    title.setJustificationType (Justification::centred);
    title.setFont (FontOptions (17.0f));
    addAndMakeVisible (title);

    // the selected trajectory's timer, as the app's Play tab (ms per point)
    speedSlider.setSliderStyle (Slider::LinearBar);
    speedSlider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    speedSlider.setRange (5.0, 200.0, 1.0);
    speedSlider.setValue (25.0, dontSendNotification);
    speedSlider.setTextValueSuffix (" ms");
    speedSlider.onValueChange = [this]
    {
        const float v = (float) speedSlider.getValue();
        room.newSpeed = v;
        const int s = room.selected;
        proc.edit ([s, v] (SondugrandeProcessor::Trajectories& t) { t[(size_t) s].speedMs = v; });
    };
    room.changed = [this]
    {
        const auto all = proc.snapshot();
        speedSlider.setValue (all[(size_t) room.selected].speedMs, dontSendNotification);
    };

    scroller.setViewedComponent (&panelBody, false);
    scroller.setScrollBarsShown (true, false);
    addAndMakeVisible (scroller);
    {
        addHeading ("Selected trajectory");
        Row t; t.label = std::make_unique<Label> ("", "Timer speed"); panelBody.addAndMakeVisible (*t.label);
        rows.push_back (std::move (t));
        panelBody.addAndMakeVisible (speedSlider);
    }
    addHeading ("Granulator");
    addSlider ("density", "Density of grains");
    addSlider ("dur", "Grain duration");
    addSlider ("transpose", "Transposition");
    addSlider ("posrand", "Position random");
    addSlider ("durrand", "Duration random");
    addSlider ("pitrand", "Transpo random");
    addToggle ("ypitch", "Y axis: transposition");
    addSlider ("ypitmin", "Y min");
    addSlider ("ypitmax", "Y max");
    addHeading ("Space");
    addChoice ("output", "Output");
    addChoice ("order", "Order");
    addChoice ("layout", "Layout");
    addSlider ("room", "Room size");
    addSlider ("rolloff", "Rolloff");
    addSlider ("air", "Air");
    addSlider ("doppler", "Doppler");
    addSlider ("spread", "Source spread");
    addSlider ("scatter", "Grain scatter");
    addSlider ("reverb", "Room reverb");
    addSlider ("revtime", "Reverb time");
    addSlider ("turn", "Scene turn");
    addSlider ("turnspeed", "Turn speed");
    addHeading ("The sound (the track's last seconds)");
    addSlider ("memory", "Sound length");
    addToggle ("freeze", "Freeze the sound");
    addSlider ("level", "Global amplitude");

    status.setColour (Label::textColourId, kDim);
    status.setFont (FontOptions (12.5f));
    addAndMakeVisible (status);
    setSize (1240, 800);
    startTimerHz (30);
}

SondugrandeEditor::~SondugrandeEditor() { setLookAndFeel (nullptr); }

void SondugrandeEditor::addHeading (const String& h)
{
    Row r; r.heading = h;
    r.control = std::make_unique<Label> ("", h);
    auto* l = static_cast<Label*> (r.control.get());
    l->setJustificationType (Justification::centred);
    l->setFont (FontOptions (16.0f));
    panelBody.addAndMakeVisible (*l);
    rows.push_back (std::move (r));
}

void SondugrandeEditor::addSlider (const char* id, const String& name)
{
    Row r;
    r.label = std::make_unique<Label> ("", name);
    auto s = std::make_unique<Slider> (Slider::LinearBar, Slider::NoTextBox);
    r.sa = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *s);
    panelBody.addAndMakeVisible (*r.label); panelBody.addAndMakeVisible (*s);
    r.control = std::move (s);
    rows.push_back (std::move (r));
}

void SondugrandeEditor::addChoice (const char* id, const String& name)
{
    Row r;
    r.label = std::make_unique<Label> ("", name);
    auto c = std::make_unique<ComboBox>();
    if (auto* p = dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter (id))) c->addItemList (p->choices, 1);
    r.ca = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id, *c);
    panelBody.addAndMakeVisible (*r.label); panelBody.addAndMakeVisible (*c);
    r.control = std::move (c);
    rows.push_back (std::move (r));
}

void SondugrandeEditor::addToggle (const char* id, const String& name)
{
    Row r;
    auto b = std::make_unique<ToggleButton> (name);
    r.ba = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, *b);
    panelBody.addAndMakeVisible (*b);
    r.control = std::move (b);
    rows.push_back (std::move (r));
}

void SondugrandeEditor::selectView (int v)
{
    for (int i = 0; i < 4; ++i) viewButtons[i].setToggleState (i == v, dontSendNotification);
    room.cam.view = v;
    room.repaint();
}

void SondugrandeEditor::selectShape (int s)
{
    for (int i = 0; i < 3; ++i) shapeButtons[i].setToggleState (i == s, dontSendNotification);
    room.shape = s;
}

void SondugrandeEditor::paint (Graphics& g)
{
    g.fillAll (kBack);
    auto r = getLocalBounds();
    g.setColour (kPanel);
    g.fillRect (r.removeFromRight (340));
    // the level meter under the panel, as the app's
    auto m = getLocalBounds().removeFromRight (340).removeFromBottom (58).reduced (24, 0).removeFromTop (14);
    const int cells = 30;
    for (int i = 0; i < cells; ++i)
    {
        const float db = -60.0f + 63.0f * (float) i / (float) cells;
        const bool on = Decibels::gainToDecibels (meter, -100.0f) >= db;
        const Colour c = i < cells * 0.7f ? Colour (0xff2e9a3a) : (i < cells * 0.88f ? Colour (0xffb8a22a) : Colour (0xffb82a2a));
        g.setColour (on ? c : c.withAlpha (0.22f));
        g.fillRect (m.getX() + i * m.getWidth() / cells + 1, m.getY(), m.getWidth() / cells - 2, m.getHeight());
    }
}

void SondugrandeEditor::layoutPanel()
{
    int y = 4;
    const int w = 300;
    size_t i = 0;
    for (auto& r : rows)
    {
        if (r.heading.isNotEmpty())
        {
            y += i > 0 ? 10 : 0;
            r.control->setBounds (0, y, w, 22);
            y += 26; ++i; continue;
        }
        if (r.label && ! r.control && i == 1)   // the timer row
        {
            r.label->setBounds (0, y, 110, 22);
            speedSlider.setBounds (112, y + 2, w - 116, 18);
            y += 26; ++i; continue;
        }
        if (auto* tb = dynamic_cast<ToggleButton*> (r.control.get())) tb->setBounds (0, y, w, 22);
        else
        {
            if (r.label) r.label->setBounds (0, y, 110, 22);
            if (r.control) r.control->setBounds (112, y + 2, w - 116, dynamic_cast<ComboBox*> (r.control.get()) ? 20 : 18);
        }
        y += 26; ++i;
    }
    panelBody.setSize (w, y + 8);
}

void SondugrandeEditor::resized()
{
    auto r = getLocalBounds();
    auto panel = r.removeFromRight (340).reduced (16, 10);
    status.setBounds (r.removeFromBottom (24).reduced (10, 0));
    auto top = r.removeFromTop (36).reduced (10, 6);
    top.removeFromLeft (8);
    for (auto& b : viewButtons) { b.setBounds (top.removeFromLeft (56)); top.removeFromLeft (6); }
    top.removeFromLeft (30);
    for (auto& b : shapeButtons) { b.setBounds (top.removeFromLeft (62)); top.removeFromLeft (6); }
    room.setBounds (r);

    title.setBounds (panel.removeFromTop (26));
    auto bar = panel.removeFromTop (28);
    clearButton.setBounds (bar.removeFromLeft (bar.getWidth() / 2 - 4));
    bar.removeFromLeft (8);
    deleteButton.setBounds (bar);
    panel.removeFromTop (6);
    panel.removeFromBottom (62);
    scroller.setBounds (panel);
    layoutPanel();
}

void SondugrandeEditor::timerCallback()
{
    meter = std::max (proc.engine.peak.load(), meter * 0.85f);
    static const char* nth[] = { "", "1st", "2nd", "3rd", "4th", "5th", "6th", "7th" };
    const int md = proc.engine.modeNow.load(), o = proc.engine.orderNow.load(), out = proc.outputs();
    String s = String ("Out: ") + kModeName[md] + ", " + nth[jlimit (1, 7, o)] + " order (" + String (ambi::chFor (o)) + " channels) to "
               + String (out) + (out == 1 ? " channel" : " channels");
    if (md == mode::Ambisonics && o < 1 + (int) proc.apvts.getRawParameterValue ("order")->load())
        s << "  -  the track has room for " << nth[jlimit (1, 7, o)] << " order (7th needs 64 channels)";
    status.setText (s + "    latency " + String (kBlock) + " samples", dontSendNotification);
    room.repaint();
    repaint (getLocalBounds().removeFromRight (340).removeFromBottom (60));
}
