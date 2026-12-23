#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Layout.h"
#include "GhostTrail.h"

// Shared look: the design's lettering, its cyan, and dark menus.
struct GhostLook : juce::LookAndFeel_V4
{
    GhostLook();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override { return typeface; }
    juce::Font getPopupMenuFont() override { return font (15.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return font (14.0f); }
    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;

    juce::Font font (float height) const { return juce::Font (juce::FontOptions (typeface).withHeight (height)); }
    juce::Font fontWithCapHeight (float capHeight) const;

    juce::Typeface::Ptr typeface;
};

// Everything below paints itself in design pixels, so it is sharp at any size.

struct GhostKnob : juce::Slider
{
    GhostKnob (const Layout::Knob&, bool twoWay);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Rectangle<float> getArea() const;      // on the design

    const Layout::Knob place;
    const bool twoWay;                           // light grows from the top to either side
    void setDimmed (bool);                       // when the knob has no effect
    bool dimmed = false;
    juce::Image art, body;                       // as loaded; at screen resolution
    float bodyScale = 0.0f;
};

struct GhostFader : juce::Slider
{
    explicit GhostFader (const Layout::Fader&);
    void paint (juce::Graphics&) override;
    juce::Rectangle<float> getArea() const;

    const Layout::Fader place;
};

class GhostEchoEditor : public juce::AudioProcessorEditor,
                        private juce::Timer
{
public:
    explicit GhostEchoEditor (GhostEchoProcessor&);
    ~GhostEchoEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Brings the names and the blue ghosts up to date at once. Public for tests.
    void refresh();

private:
    // The box that shows the echo time. Click for the list, scroll to step.
    struct RhythmBox : juce::Component
    {
        explicit RhythmBox (GhostEchoProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void choose (int index);
        void step (int delta);       // through the menu's order
        void refresh();

        GhostEchoProcessor& proc;
        int shown = 0;
        float wheel = 0.0f;
    };

    // Small switch under the Color knob. Lit means Color is out of the way.
    struct BypassButton : juce::Button
    {
        BypassButton() : juce::Button ("Color Bypass")
        {
            setClickingTogglesState (true);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }
        void paintButton (juce::Graphics&, bool isOver, bool isDown) override;
    };

    // Left and right arrows step through the presets; the name opens the list.
    struct PresetBar : juce::Component
    {
        explicit PresetBar (GhostEchoProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void step (int delta);
        void showMenu();
        void refresh();

        GhostEchoProcessor& proc;
        juce::String shownText;
    };

    void timerCallback() override;
    void refreshNames();
    GhostTrail::Look wantedGhosts() const;
    void showGhosts (GhostTrail::Look);
    void drawLabels (juce::Graphics&) const;

    GhostEchoProcessor& processor;
    GhostLook look;
    juce::Image panelArt, face;                  // as loaded; at screen resolution, with the words
    float faceScale = 0.0f;
    GhostTrail trail;
    GhostTrail::Look ghosts, drawnGhosts;        // as they should be; as they are on the face

    juce::OwnedArray<GhostKnob> knobs;
    juce::OwnedArray<GhostFader> faders;
    RhythmBox rhythmBox { processor };
    PresetBar presetBar { processor };
    BypassButton bypass;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> attachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostEchoEditor)
};
