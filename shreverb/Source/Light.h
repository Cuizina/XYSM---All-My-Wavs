#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

// The picture: one surface, round knobs and one light from the left. Everything that moves is light or shadow.
//
// Every pixel is worked out here, in rows shared between a few threads. What stays put (the grain of the
// surface, how each knob catches the light) is kept, so a new frame only has to add shadows, leaves and glow.
struct Scene
{
    int tab = 0;
    float seconds = 0.5f;       // Size: how long the shadows are
    float color = 0.5f;         // the surface, warm to cold
    float solid = 0.5f;         // the shadows, from Mix and Duck: 0 is gone, 1 is dark
    float sway = 0;             // -1 to 1, from Move
    float time = 0, stir = 0;   // for the leaves and the glow, and how far they move
    float glow = 0;             // Sheen
    bool operator== (const Scene& o) const { return tab == o.tab && seconds == o.seconds && color == o.color && solid == o.solid && sway == o.sway && time == o.time && stir == o.stir && glow == o.glow; }
};

namespace Plan          // of the window, 1500 by 940
{
    constexpr int wide = 1500, high = 940;
    constexpr float sizeX = 310, sizeY = 372, sizeR = 132, rowY = 716, knobR = 50, buttonR = 42, first = 255, across = 990;
    constexpr int knobs (int tab) { return tab == 2 ? 7 : 5; }
    constexpr float knobX (int tab, int i) { return first + across * (float) i / (float) (knobs (tab) - 1); }
    constexpr int droneAt = 4;
    constexpr float tabHalf = 90;
    constexpr float tabX (int i) { return 380.0f + 190.0f * (float) i; }
    float tint (int tab, float color);      // each tab has its own place between clay and blue, and Color moves it either way
    float length (float seconds);           // of the Size knob's shadow. The same scale on all three tabs
    juce::Colour ink (float color);         // for words on white
}

class Light
{
public:
    Light();
    ~Light() { pool.removeAllJobs (true, 2000); }
    // The picture at this many pixels per unit of the plan. Only redone when something changed.
    const juce::Image& render (const Scene&, float scale);
    float lastWork = 0;         // ms
    juce::Rectangle<float> changed;     // by the last render, in the plan

private:
    struct Knob { float x, y, r, tall; bool square; };
    struct Shape { juce::Rectangle<int> area; std::vector<float> part; };           // one knob, `parts` numbers a pixel
    struct Cast { float x, y, r, length; bool square; };
    static constexpr int parts = 10, cell = 4, margin = 40, grainSize = 512;

    void layOut (float scale);
    void bake (int tab);
    void bakeKnob (Shape&, const Knob&) const;
    void leaves();
    void moveLeaves (const Scene&);
    void moveGlow (const Scene&, float length);
    struct Reach { int from, to; };
    Reach reach (const Cast&, float y, float dx, float dy) const;       // the pixels of a row it can touch
    void shade (std::vector<float>& mask, int row, const Cast*, int count, int from, int to) const;
    void inRows (int rows, const std::function<void (int, int)>&);
    static float distance (bool square, float r, float x, float y);

    float k = 0; int w = 0, h = 0, baked = -1, stripRows = 0;
    juce::Image picture; Scene drawn; bool ready = false;
    std::vector<float> grain, relief; std::vector<juce::uint8> dust;       // a tile of the surface: height, slope towards the light, and dither
    std::vector<float> sun, sky, strip;             // how much of each light every pixel sends back
    std::vector<float> leafNear, leafFar, dapple;   // on a coarse grid
    int gw = 0, gh = 0;
    std::vector<float> beams; int bw = 0, bh = 0; juce::Rectangle<int> beamArea; std::vector<float> gloss;
    Shape shapes[8]; std::vector<uint16_t> film;
    Cast before[8] {}; float beforeX = 1, beforeY = 0; std::vector<int> leafAt; std::vector<float> leafPart;
    float dirX = 1, dirY = 0, soft = 0.01f;
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Sh'Reverb picture").withNumberOfThreads (juce::jlimit (1, 3, juce::SystemStats::getNumPhysicalCpus() - 1)) };
};
