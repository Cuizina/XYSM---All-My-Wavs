#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Layout.h"

struct Sampler;

// The tape machine in the middle. Lives in its own opaque component so that a
// moving tape only ever redraws this part of the window. Its picture is made at
// the screen's own resolution, so it is as sharp as the screen allows.
class TapeMachine : public juce::Component
{
public:
    TapeMachine();

    // Moves the tape on by this many seconds. wobble (0..1) makes the motor uneven.
    // Returns false when everything has come to rest.
    bool advance (float seconds, bool running, float wobble);

    // Draws the reels, rollers and tape as they stand into the picture.
    void render();

    // Remakes the picture if the window or screen has changed. True if it did.
    bool matchScreen();

    // Where this component sits: panel pixel = view + component pixel / scale.
    void setView (float scale, juce::Point<float> panelPositionOfCorner);
    juce::Rectangle<int> getMovingArea() const;

    void paint (juce::Graphics&) override;

private:
    struct Dot { int target, row; juce::uint16 angle, edge; };     // one pixel of a disc
    struct Texel { juce::uint8 b, g, r, shiny; };

    void build (float pixelsPerPanelPixel);

    juce::Image windowArt, shineArt, reelArt, metalArt, rollerArt;   // as loaded
    juce::Image base, shine, picture;                      // at screen resolution

    // A reel or roller: its surface unrolled (rows x angles), and where it shows.
    struct Disc
    {
        std::vector<Texel> texture;
        std::vector<Dot> dots;
        int angles = 1;
        float turn = 0.0f;
    };
    Disc discs[Layout::numTurning];

    float scale = 1.0f, detail = 0.0f, screenScale = 1.0f;
    juce::Point<float> corner;
    float speed = 0.0f, motor = 0.0f, tapePosition = 0.0f;
};

// The whole face is the original artwork, cut into layers by tools/prepare-art.py and
// put together at the screen's own resolution.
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

    // Remakes the picture if the window or screen has changed.
    void matchScreen();
    TapeMachine& getMachine() { return machine; }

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

    // Left and right arrows step through the presets; the name opens the list.
    struct PresetBar : juce::Component
    {
        explicit PresetBar (TapeShtProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void refresh();

    private:
        void step (int delta);
        void showMenu();

        TapeShtProcessor& proc;
        juce::String shownText;
    };

    void timerCallback() override;
    void drawKnob (int index, float value);
    void drawTitle();
    void drawSlider (float value);
    void drawModeWords (int selected);
    juce::AffineTransform toView() const;
    juce::Rectangle<int> facePixels (Layout::Area) const;
    void repaintFace (juce::Rectangle<int> area);

    TapeShtProcessor& processor;
    juce::LookAndFeel_V4 look;

    juce::Image panelArt, ringArt, capArt, handleArt, titleArt;     // as loaded
    juce::Image panel, rings[Layout::numKnobs], titleInk;           // at screen resolution
    std::unique_ptr<Sampler> caps, handle;
    juce::Image face;                                               // what is shown
    float detail = 0.0f, screenScale = 1.0f;                        // face pixels per panel pixel
    int lastWidth = 0;
    double renderTime = 0.0;                                        // seconds to turn the tape, averaged
    bool skipFrame = false;

    TapeMachine machine;
    PresetBar presetBar { processor };
    HiddenSlider knobs[Layout::numKnobs], aggression;
    ModeWord words[3];
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> attachments[Layout::numKnobs + 1];

    float shown[Layout::numKnobs + 1];
    int shownMode = -1;

    juce::uint32 lastBlockCount = 0, lastBlockTime = 0, lastTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeShtEditor)
};
