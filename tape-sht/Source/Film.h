#pragma once

#include <juce_graphics/juce_graphics.h>
#include <vector>

// Plays a short MPEG-1 clip from memory (ThirdParty/pl_mpeg.h), a frame at a time.
class Film
{
public:
    Film (const void* data, int size);
    ~Film();

    int getWidth() const  { return width; }
    int getHeight() const { return height; }

    // Unpacks up to and including this frame. False when there is nothing new to show.
    bool show (int frame);
    int current() const { return frameShown; }

    // The frame as a picture.
    void copyTo (juce::Image& target) const;

    // For a frame with colour on top and how much shows through it underneath:
    // lays it over a picture half as high as the frame.
    void layOver (const juce::Image& below, juce::Image& target) const;

private:
    struct Decoder;
    std::unique_ptr<Decoder> decoder;
    int width = 0, height = 0, frameShown = -1;
};
