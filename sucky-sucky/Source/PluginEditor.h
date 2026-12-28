#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Pinch.h"
#include "Secret.h"

struct PinkLook : juce::LookAndFeel_V4
{
    void drawCornerResizer (juce::Graphics&, int w, int h, bool over, bool dragging) override;
};

// The one dial. Drag up or down to turn it, double-click to send it back to 0.
struct Dial : juce::Slider
{
    Dial();
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent& e) override { if (locked) return; Slider::mouseDrag (e); if (movedByHand) movedByHand(); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { if (! locked) Slider::mouseWheelMove (e, w); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (locked) return; Slider::mouseDoubleClick (e); if (movedByHand) movedByHand(); }
    std::function<void()> movedByHand;
    bool locked = false;            // while it turns back by itself, and until the mouse is let go after that
};

// One of the boxes, a small balloon with a letter on it. Darker when it is off.
struct Box : juce::Button
{
    explicit Box (const juce::String& letter) : Button (letter) { setClickingTogglesState (true); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void mouseEnter (const juce::MouseEvent& e) override { Button::mouseEnter (e); if (hover) hover (true); }
    void mouseExit (const juce::MouseEvent& e) override { Button::mouseExit (e); if (hover) hover (false); }
    std::function<void (bool)> hover;
};

// A little sign with an explanation on it, hanging from the top of its area or standing on the bottom.
struct Note : juce::Component
{
    explicit Note (bool fromBottom) : standing (fromBottom) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    void show (bool on) { setVisible (on); if (on) toFront (false); }
    std::function<juce::String()> words;
    const bool standing;
};

// The small i. The page shows what it has to say while the mouse is on it.
struct Info : juce::Component
{
    Info() { setTitle ("What Sucky does"); }
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover (true); }
    void mouseExit (const juce::MouseEvent&) override { hover (false); }
    void hover (bool on) { note.show (on); repaint(); }
    Note note { false };
};

// A pink square: the logo on top, the dial below it. The further the dial, the further the
// middle of the logo is pulled in. The skin follows on a spring, so it wobbles a little.
// The secret code plays a short scene: the whole word is sucked away and bounces back, and spits out
// the three boxes, which drop to their place and bounce until they lie still. The dial goes back to 0.
struct Page : juce::Component, private juce::Timer
{
    static constexpr int side = 500;

    explicit Page (SuckyProcessor&);
    ~Page() override { turnBack (1); }
    void paint (juce::Graphics&) override;
    void step (float seconds);
    void settle();              // straight to where the dial is
    float pinched() const { return at; }
    void showBoxes();
    void playScene();
    bool isPlaying() const { return scene >= 0; }

    Dial dial;
    Box left { "L" }, mid { "M" }, right { "R" }, match { "GM" };
    Info info;
    Note matchNote { true };

private:
    void timerCallback() override;

    SuckyProcessor& proc;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    juce::AudioProcessorValueTreeState::ButtonAttachment leftOn, midOn, rightOn, matchOn;
    CodeWatcher code;
    void stepScene (float seconds);
    void turnBack (float along);
    bool turning = false; float turnedFrom = 0;
    float scene = -1, logoSize = 1;     // seconds into the scene, or -1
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
