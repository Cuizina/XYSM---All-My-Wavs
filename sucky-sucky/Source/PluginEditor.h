#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Pinch.h"

struct PinkLook : juce::LookAndFeel_V4
{
    void drawCornerResizer (juce::Graphics&, int w, int h, bool over, bool dragging) override;
};

// The one dial. Drag up or down to turn it, double-click to send it back to 0.
struct Dial : juce::Slider
{
    Dial();
    void paint (juce::Graphics&) override;
};

// A pink square: the logo on top, the dial below it. The further the dial, the further the
// middle of the logo is pulled in. The skin follows on a spring, so it wobbles a little.
struct Page : juce::Component, private juce::Timer
{
    static constexpr int side = 500;

    explicit Page (SuckyProcessor&);
    void paint (juce::Graphics&) override;
    void step (float seconds);
    void settle();              // straight to where the dial is
    float pinched() const { return at; }

    Dial dial;

private:
    void timerCallback() override;

    SuckyProcessor& proc;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    Pinch pinch;
    juce::Image logo, shadow;
    float at = 0, speed = 0, drawnAt = -1;
    int drawnWidth = 0;
    double last = 0;
};

class SuckyEditor : public juce::AudioProcessorEditor
{
public:
    explicit SuckyEditor (SuckyProcessor&);
    ~SuckyEditor() override { setLookAndFeel (nullptr); }
    void resized() override { page.setTransform (juce::AffineTransform::scale ((float) getWidth() / Page::side)); }
    PinkLook look;
    Page page;
};
