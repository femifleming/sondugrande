// Sondugrande plug-in window: the application's room on the left (3D / Top / Front / Side, draw on
// the floor at the pen's height, Cmd/Ctrl to lift the pen), its controls on the right.
// Part of Sondugrande, a derivative of SoundGrain (Olivier Belanger), GPL version 3 or later.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace sdg::ui
{
// the application's look: dark window, red for what is chosen, lilac-grey sliders with the value on the thumb
struct Look : juce::LookAndFeel_V4
{
    Look();
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return juce::FontOptions ((float) h * 0.55f); }
};

class Room : public juce::Component
{
public:
    explicit Room (SondugrandeProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

    space::Camera cam;
    int shape = 0;            // 0 free, 1 circle, 2 line
    float penZ = 0.0f;        // the pen's height (canvas units)
    int selected = 0;
    float newSpeed = 25.0f;
    std::function<void()> changed;
    void deleteSelected();
    void clearAll();

private:
    SondugrandeProcessor& proc;
    bool canvasAt (juce::Point<float> p, Vec3& out) const;   // the pen's place under the mouse
    juce::Point<float> toScreen (Vec3 canvas, bool& ok) const;
    int hitLabel (juce::Point<float> p) const;
    enum Drag { None, Drawing, Moving, Orbit } drag = None;
    std::vector<Vec3> stroke;
    Vec3 start {}, lastCanvas {};
    juce::Point<float> lastMouse;
    int target = -1;
};

class Panel;
} // namespace sdg::ui

class SondugrandeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SondugrandeEditor (SondugrandeProcessor&);
    ~SondugrandeEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    SondugrandeProcessor& proc;
    sdg::ui::Look look;
    sdg::ui::Room room;
    juce::TextButton viewButtons[4], shapeButtons[3], clearButton { "Clear" }, deleteButton { "Delete" };
    juce::Slider penSlider, speedSlider;
    juce::Label title, status;

    struct Row { std::unique_ptr<juce::Label> label; std::unique_ptr<juce::Component> control;
                 std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sa;
                 std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ca;
                 std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ba;
                 juce::String heading; };
    std::vector<Row> rows;
    juce::Viewport scroller;
    juce::Component panelBody;
    float meter = 0.0f;
    void addHeading (const juce::String&);
    void addSlider (const char* id, const juce::String& name);
    void addChoice (const char* id, const juce::String& name);
    void addToggle (const char* id, const juce::String& name);
    void layoutPanel();
    void selectView (int);
    void selectShape (int);
};
