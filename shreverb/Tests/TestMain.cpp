#include <ctime>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; ShReverbProcessor p; p.prepareToPlay (48000, 512); ShReverbEditor e (p); juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "out"); out.createDirectory();
    for (int t = 0; t < 3; ++t) { p.choosePreset (t, 0); e.show (t); e.step (0, true); auto im = e.createComponentSnapshot (e.getLocalBounds(), false, 1.333f); std::cout << e.light.lastWork; auto still = e.scene; e.light.render (e.scene, 1.5f); float sum = 0; const auto c0 = std::clock(); for (int i = 0; i < 40; ++i) { e.scene.time += .1f; e.scene.sway = .3f * std::sin ((float) i * .2f); e.light.render (e.scene, 1.5f); sum += e.light.lastWork; } const auto partly = e.light.render (e.scene, 1.5f).createCopy(); Light other; const auto fully = other.render (e.scene, 1.5f); int off = 0; for (int y = 0; y < partly.getHeight(); y += 3) for (int x = 0; x < partly.getWidth(); x += 3) off += partly.getPixelAt (x, y) != fully.getPixelAt (x, y); std::cout << " partly wrong " << off; std::cout << " cpu " << 1000.0 * (double) (std::clock() - c0) / CLOCKS_PER_SEC / 40 << " ms (with one full)"; e.scene = still; std::cout << " then " << sum / 40 << " ms\n"; auto f = out.getChildFile (juce::String (ID::roomNames[t]) + ".png"); f.deleteFile(); juce::FileOutputStream s (f); juce::PNGImageFormat().writeImageToStream (im, s); }
}
