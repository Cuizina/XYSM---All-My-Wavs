#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Scene.h"

namespace Look
{
    juce::Font font (float size, bool bold = false, float spacing = 0);
    const juce::Colour ink { 0xffdfeef0 }, dim { 0xff6d8287 }, faint { 0xff4f666b }, soft { 0xff8ea3a8 }, teal { 0xff00a9c2 }, bright { 0xff52e4f5 }, red { 0xffff4d4d }, groove { 0xff142125 };
}

// The black part of the window: the light behind everything, the logo and the chosen view.
// Used in the window (560 high, with the numbers under it) and on its own in full screen (720 high).
struct Stage : juce::Component
{
    Stage (Scene&, bool fullScreen);
    void paint (juce::Graphics&) override;
    void choose (int view, bool atOnce = false);
    void fade (float seconds);          // towards the chosen view

    float lastPaint = 0;                // how long drawing takes, ms

private:
    static constexpr int cell = 4;      // the glow is worked out on a coarse grid, in units of the design
    void light();
    void logo (juce::Graphics&);
    void spectrum (juce::Graphics&, float seen);
    void cloud (juce::Graphics&, float seen, float pixels);
    void wave (juce::Graphics&, float seen);
    juce::Path barShapes() const;
    void addGlow (float amount, float blur);
    void drawCoarse (std::function<void (juce::Graphics&)>);
    static void blur (std::vector<float>&, int w, int h, float sigma);

    Scene& scene;
    const bool full;
    int chosen = 0;
    float mix[3] { 1, 0, 0 };

    juce::Path letters, edges;
    float logoScale = 0; juce::Point<float> logoAt;
    int gw = 0, gh = 0;
    std::vector<float> glow, layer, halo, grain, dustLight;     // red, green, blue in turn; halo is the logo's light
    juce::Image backdrop, coarse, dustPicture;
};
