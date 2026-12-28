#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Stage.h"

struct DarkLook : juce::LookAndFeel_V4
{
    void drawCornerResizer (juce::Graphics&, int w, int h, bool over, bool dragging) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int> mouse, juce::Rectangle<int> area) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
};

// Spectrum, Cloud, Wave.
struct Tabs : juce::Component
{
    Tabs();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { point (at (e.position.x)); }
    void mouseExit (const juce::MouseEvent&) override { point (-1); }
    void mouseDown (const juce::MouseEvent& e) override { if (picked) picked (at (e.position.x)); }
    void show (int v) { if (v != view) { view = v; repaint(); } }
    std::function<void (int)> picked;
    int view = 0;
private:
    int at (float x) const { return juce::jlimit (0, 2, (int) (x / 112)); }
    void point (int i) { if (i != over) { over = i; repaint(); } }
    int over = -1;
};

struct Icon : juce::Button
{
    enum Kind { grow, shrink, again };
    Icon (Kind, const juce::String& title, const juce::String& hint);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    const Kind kind;
};

// The numbers along the bottom.
struct Strip : juce::Component, juce::TooltipClient
{
    explicit Strip (Meter&);
    void paint (juce::Graphics&) override;
    void resized() override { startOver.setBounds (70, 21, 25, 25); }
    juce::String getTooltip() override;
    void step (float seconds, bool settle = false);
    Icon startOver { Icon::again, "Start over", "Start over: clears Whole song and True Peak. Click it, then play the song from the start." };
private:
    Meter& meter;
    struct Values { float now = -70, three = -70, whole = -70, peak = Meter::none, punch = Meter::none, mono = 1, width[3] {}; } shown, moving;
    float sinceText = 1, sinceDrawn = 1, calmMono = 1;
    bool heard = false;
};

// The logo and the visuals alone, over the whole screen. Move the mouse for the buttons. Esc or a double-click closes it.
struct FullScreen : juce::Component
{
    FullScreen (Scene&, juce::LookAndFeel&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    bool keyPressed (const juce::KeyPress&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (e.originalComponent == this && close) close(); }
    void step (float seconds);
    void userTriedToCloseWindow() override { if (close) close(); }

    std::function<void()> close;
    std::function<void (int)> pick;
    Stage stage;
    Tabs tabs;
    Icon leave { Icon::shrink, "Leave full screen", "Leave full screen (Esc)" };
private:
    void showButtons (bool);
    float idle = 0;
    juce::Point<int> lastMouse;
};

class ReliantEditor : public juce::AudioProcessorEditor
{
public:
    static constexpr int wide = 1200, high = 720, narrowest = 800, widest = 2400;

    explicit ReliantEditor (ReliantProcessor&);
    ~ReliantEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override;

    void step (float seconds);
    void choose (int view);
    void openFullScreen();
    void closeFullScreen();

    ReliantProcessor& proc;
    DarkLook look;
    Scene scene;

    struct Page : juce::Component { void paintOverChildren (juce::Graphics&) override; } page;
    Stage stage;
    Tabs tabs;
    Icon grow { Icon::grow, "Full screen", "Full screen: only the logo and the visuals, ready to record. Press Esc to come back." };
    Strip strip;
    std::unique_ptr<FullScreen> big;

private:
    void tick();
    void follow (juce::Component&);
    std::unique_ptr<juce::TooltipWindow> hints;
    std::unique_ptr<juce::VBlankAttachment> frames;
    double last = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReliantEditor)
};
