#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Layout.h"
#include "Secret.h"

struct Sampler;
class Film;

// The tape machine in the middle. Lives in its own opaque component so that a
// moving tape only ever redraws this part of the window. Its picture is made at
// the screen's own resolution, so it is as sharp as the screen allows.
class TapeMachine : public juce::Component
{
public:
    TapeMachine();

    // A copy with the same artwork, but without the tape threaded through it.
    TapeMachine (const TapeMachine& withTape, juce::Image bareWindow);

    // Moves the tape on by this many seconds. wobble (0..1) makes the motor uneven.
    // Returns false when everything has come to rest.
    bool advance (float seconds, bool running, float wobble);

    // For the hidden scene: turns one reel or roller by hand. blur is how far it turns while a
    // camera's shutter would be open, in turns.
    void turnBy (int disc, float turns, float blur);
    void moveTape (float panelPixels, float multipleOfNormalSpeed);
    void prepareToBlur();
    void rest (bool forgetBlur);
    float getSpeed() const { return speed; }
    void copyTurnsFrom (const TapeMachine&);
    const juce::Image& getPicture() const { return picture; }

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
        std::vector<std::vector<Texel>> softer;     // half, a quarter, an eighth ... as many angles
        float blur = 0.0f;
        std::vector<Dot> dots;
        int angles = 1;
        float turn = 0.0f;
    };
    Disc discs[Layout::numTurning];

    float scale = 1.0f, detail = 0.0f, screenScale = 1.0f;
    juce::Point<float> corner;
    bool threaded = true;
    float glintStrength = 1.0f;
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

    // The hidden scene: the machine eats the tape, winds it back in, and the Radio rises.
    // It is silent and only ever touches the picture, apart from putting the knobs back
    // to where they were before the code. Public for tests, which step it by hand.
    void startScene();
    void stepScene (double seconds);
    void endScene();
    bool isScenePlaying() const { return scene != nullptr; }
    bool showsRadioKnobs() const { return radioKnobs[0].isVisible(); }
    CodeWatcher& getWatcher() { return watcher; }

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

    struct Scene;
    struct SceneRemover { void operator() (Scene*) const; };
    struct SceneLayer : juce::Component
    {
        explicit SceneLayer (TapeShtEditor& e) : editor (e) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override { editor.endScene(); }
        TapeShtEditor& editor;
    };

    void timerCallback() override;
    CodeWatcher::Values readCode() const;
    void putKnobsBack();
    void drawRadio();
    void drawRadioFilm();
    void layFilmOnFace (const juce::Image& film, float strength);
    void shrinkFace (juce::Image& target, int width, int height) const;
    static constexpr const char* radioIds[2] = { ParamIDs::radioMix, ParamIDs::radioFilter };
    bool songIsRolling();
    juce::AffineTransform knocked() const;
    void drawKnob (int index, float value);
    void drawTitle();
    void drawSlider (float value);
    void drawModeWords (int selected);
    juce::AffineTransform toView() const;
    juce::Rectangle<int> facePixels (Layout::Area) const;
    void repaintFace (juce::Rectangle<int> area);

    TapeShtProcessor& processor;
    juce::LookAndFeel_V4 look;

    juce::Image panelArt, ringArt, capArt, handleArt, titleArt, radioArt, radioLitArt;     // as loaded
    juce::Image panel, rings[Layout::numKnobs], titleInk, radioStill, radioLit;           // at screen resolution
    std::unique_ptr<Sampler> caps, handle, radioCaps;
    juce::Image face;                                               // what is shown
    float detail = 0.0f, screenScale = 1.0f;                        // face pixels per panel pixel
    int lastWidth = 0;
    double renderTime = 0.0;                                        // seconds to turn the tape, averaged
    bool skipFrame = false;

    TapeMachine machine;
    PresetBar presetBar { processor };
    HiddenSlider knobs[Layout::numKnobs], aggression, radioKnobs[2];
    ModeWord words[3];
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> attachments[Layout::numKnobs + 3];

    float shown[Layout::numKnobs + 1];
    int shownMode = -1;
    float shownRadio[3] = { 99.0f, 99.0f, 99.0f };      // Mix, Filter and how much of it is there

    CodeWatcher watcher;
    SceneLayer sceneLayer { *this };
    std::unique_ptr<Scene, SceneRemover> scene;
    float radioThere = 0.0f;
    juce::Point<float> shake;                           // how far the window is knocked, in panel pixels
    float shakeRoom = 0.0f;                             // how much bigger it is drawn meanwhile, to hide the edges
    bool faceChanged = true;

    juce::uint32 lastBlockCount = 0, lastBlockTime = 0, lastTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeShtEditor)
};
