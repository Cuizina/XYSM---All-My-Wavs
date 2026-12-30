#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// The picture: one surface, round knobs and one light from the left. It is still: only the vertical dials move in it, and the hidden knobs when they're found.
//
// Every pixel is worked out here, right where the window is drawn. No threads: 1.0 shared the work between a few, and
// that took Logic down. What never changes (the grain of the surface, how each knob catches the light) is kept, so a
// new picture only has to add shadows, leaves and glow.
struct Scene
{
    int tab = 0;
    float solid = 0.5f;         // the shadows: 0 is gone, 1 is dark
    float dial[3] = { 0, 0, 0 };        // where the vertical dials stand, 0 at the bottom and 1 at the top
    float rise[3] = { 1, 1, 1 };         // High Cut, Low Cut and Drone: 0 is level with the surface and not to be seen, 1 is as tall as the others
    bool operator== (const Scene& o) const { return rise[0] == o.rise[0] && rise[1] == o.rise[1] && rise[2] == o.rise[2] && tab == o.tab && solid == o.solid && dial[0] == o.dial[0] && dial[1] == o.dial[1] && dial[2] == o.dial[2]; }
};

namespace Plan          // of the window, 1500 by 940
{
    constexpr int wide = 1500, high = 940;
    constexpr float sizeX = 310, sizeY = 372, sizeR = 132, rowY = 716, knobR = 50, buttonR = 42, first = 255, across = 990;
    constexpr int knobs (int tab) { return tab == 2 ? 6 : 5; }
    constexpr float knobX (int tab, int i) { return first + across * (float) i / (float) (knobs (tab) - 1); }
    constexpr int droneAt = 5;
    constexpr float tabHalf = 90;
    constexpr float tabX (int i) { return 380.0f + 190.0f * (float) i; }
    // The vertical dials: a little shorter than the Size knob and level with it, on either side of the last spot in the row, or on Sheen with Width right above it.
    constexpr int dials (int tab) { return tab == 2 ? 3 : 2; }
    constexpr float dialGap = 114;
    constexpr float dialX (int tab, int i) { return first + across + (tab == 2 ? dialGap : dialGap / 2) - dialGap * (float) (dials (tab) - 1 - i); }
    constexpr float dialHalf = 119, capWide = 37, capHigh = 19, dialReach = dialHalf - capHigh - 3;      // half the cap, and how far it goes up and down
    constexpr float dialY (float v) { return sizeY + dialReach * (1 - 2 * v); }
    // The two cuts: small round knobs one above the other, level with the first dial. They keep their own place.
    constexpr float cutR = 29.75f, cutApart = 57;
    constexpr float cutX (int tab) { return tab == 2 ? 1012.25f : 1085.25f; }
    constexpr float cutY (int i) { return sizeY + (i == 0 ? -cutApart : cutApart); }        // High Cut on top
    constexpr int rounds (int tab) { return knobs (tab) + 2; }
    constexpr int riser (int tab, int i) { return i >= knobs (tab) ? i - knobs (tab) : tab == 2 && i == droneAt ? 2 : -1; }        // which of the scene's `rise`, or none
    struct Round { float x, y, r; bool square; };
    constexpr Round round (int tab, int i) { const int cut = i - knobs (tab); if (cut >= 0) return { cutX (tab), cutY (cut), cutR, false }; const bool button = tab == 2 && i == droneAt; return { knobX (tab, i), rowY, button ? buttonR : knobR, button }; }
    // How long the shadows are, the big knob's and the small ones'. They never change, so turning a knob only has to draw that knob.
    struct Lengths { float big, small; };
    constexpr Lengths lengths (int tab) { return tab == 0 ? Lengths { 90, 26 } : tab == 1 ? Lengths { 259.4f, 45.5f } : Lengths { 724.5f, 74.8f }; }
    juce::Colour ink (int tab);             // for words on white
}

// One tab's picture and all it's made from. The three are kept side by side, so switching tabs only has to show another one.
struct Sheet
{
    struct Layer { juce::Image image; juce::Rectangle<int> area; } layers[2];         // around the dials and the cuts, and around Drone

protected:
    struct Shape { juce::Rectangle<int> area; std::vector<float> part; };           // one knob, `parts` numbers a pixel
    enum Stage { empty, ground, rest, light, rows, done };          // how far it has got
    float k = 0; int w = 0, h = 0, stripRows = 0, stage = empty, row = 0;
    juce::Image picture; Scene drawn;
    std::vector<float> sun, sky, strip;             // how much of each light every pixel sends back
    Shape shapes[14], feet[3]; float dialAt[3] { -1, -1, -1 }, riseAt[3] { -1, -1, -1 };      // feet: the dim ring where a riser meets the surface
};

class Light : public Sheet
{
public:
    Light();
    // The picture at this many pixels per unit of the plan. Only redone when something else is shown. What moves (the vertical dials, and
    // once the hidden knobs) only changes two small pictures that lie on top: a system that keeps its own copy then has little to copy again.
    const juce::Image& render (const Scene&, float scale);
    // Gets another tab's picture ready, a few milliseconds at a time while nobody needs the time. True once there's nothing left to do.
    bool ahead (const Scene&, float scale, double milliseconds);
    bool isReady (int tab, float scale) const { const Sheet& s = tab == open ? *this : kept[tab]; return stageOf (s) == done && scaleOf (s) == scale; }
    float lastWork = 0;         // ms
    float scaleNow() const { return stage == done ? k : 0; }
    std::vector<juce::Rectangle<float>> changed;      // what the last new picture changed, in units of the plan

private:
    struct Form { float wide, high; bool square; };            // half its size
    struct Knob { float x, y; Form form; bool clear = false; };       // clear: you can see through it
    struct Cast { float x, y; Form form; float length, dark = 1; };
    static constexpr int parts = 10, cell = 4, margin = 40, grainSize = 512;

    void layOut (float scale);
    void layGround (float scale);
    void bake (int from, int to);
    bool bakeRest (int turn);         // true after the last
    void turnTo (int tab);
    bool make (const Scene&, float scale, double until);
    void draw (const Scene&, const Scene& old, bool some, int from, int to);
    void lift();
    static int stageOf (const Sheet& s) { return s.*(&Light::stage); }
    static float scaleOf (const Sheet& s) { return s.*(&Light::k); }
    std::vector<Knob> knobsOf (int tab) const;
    void bakeKnob (Shape&, const Knob&) const;
    void leaves();
    bool glow (int from, int to);         // true once it is all there
    struct Reach { int from, to; };
    Reach reach (const Cast&, float y, float dx, float dy) const;       // the pixels of a row it can touch
    void shade (std::vector<float>& mask, int row, const Cast*, int count, int from, int to) const;
    static float distance (const Form&, float x, float y);

    Sheet kept[3]; int open = 0;            // the open one lies in this object itself, its place here is empty
    float laid = 0;             // the scale the surface below was made for
    std::vector<float> stains; int cw = 0, ch = 0;
    std::vector<float> grain, relief; std::vector<juce::uint8> dust;       // a tile of the surface: height, slope towards the light, and dither
    std::vector<float> dapple;                      // what the leaves let through, on a coarse grid
    int gw = 0, gh = 0;
    std::vector<float> beams, ribbon; int bw = 0, bh = 0; juce::Rectangle<int> beamArea; std::vector<float> gloss;
    std::vector<uint16_t> film;
    std::vector<int> leafAt; std::vector<float> leafPart;
    float dirX, dirY, soft = 0.01f;
};
