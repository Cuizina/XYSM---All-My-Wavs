#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// The whole face is Tommy's artwork. On top of it we:
//  - light each knob's ring from gray to its colour as the knob turns,
//  - tint the spray-paint logo above each knob towards that colour,
//    blending where neighbouring colours meet,
//  - turn the knob caps.
class FkrUprEditor : public juce::AudioProcessorEditor,
                     private juce::Timer
{
public:
    explicit FkrUprEditor (FkrUprProcessor&);
    ~FkrUprEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Rebuilds the tinted artwork for the given knob values (0..1). Public for tests.
    void renderArtwork (const float values[3]);
    const juce::Image& getArtwork() const { return artwork; }

private:
    // A slider that is invisible: the artwork draws the knob.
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

    void timerCallback() override;
    void buildCaps();
    juce::Colour tintAt (int x, const float values[3]) const;

    FkrUprProcessor& processor;

    juce::Image source;    // original artwork
    juce::Image artwork;   // artwork with logo and rings tinted
    juce::Image caps[3];   // knob caps cut out, so they can be turned

    HiddenKnob knobs[3];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachments[3];

    float shownValues[3] = { -1.0f, -1.0f, -1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FkrUprEditor)
};
