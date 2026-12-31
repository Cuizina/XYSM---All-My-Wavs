#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Secret.h"

// The face is Tommy's artwork, laid out as in the approved picture (idea-formant-9.png):
//  - the spray-paint logo tints towards each knob's colour as the knob turns,
//  - the three knobs are drawn smaller and a little higher, each ring lighting up in its colour,
//  - LAYERS / DRIVE / WIDTH in Inter SemiBold in the knob colours,
//  - the gray FORMANT slider at the bottom, once the secret code has been found.
// The code plays the unlock scene (idea-unlock-scene-6.mp4): the logo is wiped off like a
// window, the knobs fade away, a search bar types "create formant", and Formant, the knobs
// and the logo come back together. It is silent: the song keeps playing.
class FkrUprEditor : public juce::AudioProcessorEditor,
                     private juce::Timer
{
public:
    explicit FkrUprEditor (FkrUprProcessor&);
    ~FkrUprEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Rebuilds the tinted artwork for the given knob values (0..1). Public for tests.
    void renderArtwork (const float values[3]);

    // For tests: start the scene and show it at a given time (seconds).
    void startScene();
    void showSceneAt (float seconds);
    bool sceneIsPlaying() const { return scene != nullptr; }
    static float sceneLength();

private:
    struct HiddenKnob : public juce::Slider
    {
        HiddenKnob() : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox) {}
        void paint (juce::Graphics&) override {}
        bool hitTest (int x, int y) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            return juce::Point<float> ((float) x, (float) y).getDistanceFrom (c) <= (float) getWidth() * 0.5f;
        }
    };

    struct HiddenFader : public juce::Slider
    {
        HiddenFader() : juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox) {}
        void paint (juce::Graphics&) override {}
    };

    class PresetBar : public juce::Component
    {
    public:
        explicit PresetBar (FkrUprProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void refresh();

    private:
        void step (int delta);
        void showMenu();
        juce::String currentText() const;

        FkrUprProcessor& proc;
        juce::String shownText;
    };

    // Covers the window during the scene; a click skips to the end.
    struct SceneCover : public juce::Component
    {
        std::function<void()> onClick;
        void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
    };

    struct Scene;

    void timerCallback() override;
    void buildCaps();
    void cleanRings();
    void buildSprite (int knob, float value);
    juce::Colour tintAt (int x, const float values[3]) const;
    void readValues (float v[3]) const;
    void drawFace (juce::Graphics&, float scale, bool withKnobs);
    void drawKnobs (juce::Graphics&, float scale);
    void drawFormant (juce::Graphics&, float position, float opacity, float scale);
    void drawSearchBar (juce::Graphics&, float t, float scale);
    void prepareScene();
    void stepScene (float seconds);
    void finishScene();
    bool showsFormant() const;

    FkrUprProcessor& processor;

    juce::Image source;      // the panel without knobs (art pixels)
    juce::Image artwork;     // the panel with the logo tinted
    juce::Image knobStrip;   // the three original knobs, rings cleaned
    juce::Image knobTinted;  // the same with the rings lit
    juce::Image caps[3];     // knob caps cut out, so they can be turned
    juce::Image sprites[3];  // each knob as shown: ring, cap and glow, edges faded
    std::vector<float> spriteMask;
    juce::Image labels, formantArt, thumb;
    juce::Image cleanArt, barArt, barText, checkGray, checkGreen;
    std::vector<juce::uint16> wipeFirst, wipeSecond;
    std::vector<juce::uint8> wipeShare;

    HiddenKnob knobs[3];
    HiddenFader formantFader;
    PresetBar presetBar { processor };
    SceneCover cover;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachments[3], formantAttachment;

    float shownValues[3] = { -1.0f, -1.0f, -1.0f };
    float shownFormant = 99.0f;
    float screenScale = 1.0f;

    CodeWatcher watcher;
    std::unique_ptr<Scene> scene;
    juce::uint32 lastTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FkrUprEditor)
};
