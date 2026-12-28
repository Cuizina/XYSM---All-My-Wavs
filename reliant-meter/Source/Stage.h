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
//
// It works out every pixel itself, in rows shared between a few threads, and hands over one finished picture.
// Gradients, thin lines and big blurs are what the system's own drawing is slow at, above all on a Mac.
struct Stage : juce::Component
{
    Stage (Scene&, bool fullScreen);
    ~Stage() override { pool.removeAllJobs (true, 2000); }
    void paint (juce::Graphics&) override;
    void choose (int view, bool atOnce = false);
    void fade (float seconds);          // towards the chosen view

    float lastPaint = 0, lastWork = 0;  // how long drawing takes and how much of that is working out the picture, ms

private:
    static constexpr int cell = 4;      // the glow is worked out on a coarse grid, in units of the design
    static constexpr double mostPixels = 9.0e6;

    // Rows y0 to y1 of a picture as red, green and blue from 0 to 255. x and y of the design are scaled, then moved.
    struct Sheet
    {
        float* data; int w, y0, y1; float scale, move;
        float* row (int y, int c) const { return data + (size_t) ((y - y0) * 3 + c) * (size_t) w; }
    };
    struct Strand { std::vector<float> y, lean; float half, strength; };     // the middle of a line for every column

    void layOut (float pixels);
    void light();
    void addGlow (float amount, float blur);
    void rows (int y0, int y1, juce::Image::BitmapData&) const;
    void bars (const Sheet&, float seen) const;
    void reflection (const Sheet&, float seen) const;
    void strands (std::vector<Strand>&, int w, float scale, float move) const;
    void wave (const Sheet&, const std::vector<Strand>&, float seen) const;
    void dust (const Sheet&, float seen) const;
    void placeDust();
    void logo (const Sheet&) const;
    static void blur (std::vector<float>&, int w, int h, float sigma);

    Scene& scene;
    const bool full;
    const float floor, tall, middle, reach, swing;      // the bars' floor and height, the other views' middle and sizes
    int chosen = 0;
    float mix[3] { 1, 0, 0 };
    float logoScale = 0; juce::Point<float> logoAt;

    float scale = 0; int width = 0, height = 0;         // of the finished picture
    juce::Image picture;
    int gw = 0, gh = 0;
    std::vector<float> glow, layer, halo, distance, wideGlow;       // three planes a row, except distance
    std::vector<int> columnFrom; std::vector<float> columnPart;
    struct Masks { juce::Rectangle<int> area; std::vector<float> side, face, edge; } masks;
    struct Grain { float x, y, radius, light; int band; };
    std::vector<Grain> grains;
    std::vector<Strand> fine, rough;
    std::vector<float> noise;
    juce::WaitableEvent done;           // outlives the job that signals it
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Reliant picture").withNumberOfThreads (juce::jlimit (1, 3, juce::SystemStats::getNumPhysicalCpus() - 1)) };
};
