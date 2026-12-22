#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Layout.h"

// The turning reels and the running tape. Lives in its own opaque component so
// that a moving tape only ever redraws this part of the window.
class ReelWindow : public juce::Component
{
public:
    explicit ReelWindow (const juce::Image& panel);

    // Moves the tape on by this many seconds. wobble (0..1) makes the motor uneven.
    // Returns false when everything has come to rest.
    bool advance (float seconds, bool running, float wobble);

    // Draws the reels as they stand into the picture.
    void render();

    void setScale (float s) { scale = s; }
    void paint (juce::Graphics&) override;

private:
    struct Dot { int target; int row; juce::uint16 angle, edge; };   // one pixel of a reel

    juce::Image base, picture;
    std::vector<juce::uint8> texture[2];                   // (reelRadius * rowsPerPixel) x angles
    std::vector<Dot> dots[2];
    int angles = 0;

    float scale = 1.0f, speed = 0.0f, motor = 0.0f, tapePosition = 0.0f;
    float turn[2] { 0.0f, 0.0f };
};

// The whole face is the original artwork, cut into layers by tools/prepare-art.py.
// Rings light up as their knob turns, the caps and the slider move, the chosen
// Mono / Stereo / Wide word glows, and the reels run while the song plays.
class TapeShtEditor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit TapeShtEditor (TapeShtProcessor&);
    ~TapeShtEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Brings the picture up to date with the knobs. Public for tests.
    void refresh();
    ReelWindow& getReels() { return *reels; }

private:
    // The artwork shows the control; these only handle the mouse.
    struct HiddenSlider : juce::Slider
    {
        HiddenSlider() { setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); }
        void paint (juce::Graphics&) override {}
    };

    struct ModeWord : juce::Component
    {
        std::function<void()> onClick;
        void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
    };

    void timerCallback() override;
    void drawKnob (int index, float value);
    void drawSlider (float value);
    void drawModeWords (int selected);
    juce::AffineTransform toView() const;
    void repaintArt (juce::Rectangle<int> area);

    TapeShtProcessor& processor;
    juce::LookAndFeel_V4 look;

    juce::Image panel, rings, caps, handle;   // layers, never changed
    juce::Image face;                         // what is shown

    std::unique_ptr<ReelWindow> reels;
    HiddenSlider knobs[Layout::numKnobs], aggression;
    ModeWord words[3];
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> attachments[Layout::numKnobs + 1];

    float shown[Layout::numKnobs + 1];
    int shownMode = -1;

    juce::uint32 lastBlockCount = 0, lastBlockTime = 0, lastTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeShtEditor)
};
