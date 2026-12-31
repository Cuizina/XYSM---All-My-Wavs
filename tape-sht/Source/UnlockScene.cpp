#include "PluginEditor.h"
#include "Film.h"
#include "BinaryData.h"

using namespace Layout;

// The hidden scene. The jumbled tape and the rising Radio are two short clips made ahead of
// time; the reels, the rollers and the shaking are drawn live round them.
namespace
{
    constexpr double snap = 2.4, tapeStill = 6.0, knobsBack = 6.2, pull = 6.4, wound = 9.2, rise = 9.55, settled = 13.85, over = 14.25;
    constexpr int tapeW = 1232, tapeH = 712;           // the clip covers the whole window at up to this size
    constexpr double tapeRate = 30.0, radioRate = 60.0;
    constexpr float shutter = 1.0f / 60.0f;            // of the camera that isn't there

    float ease (double e0, double e1, double x)
    {
        const double t = juce::jlimit (0.0, 1.0, (x - e0) / (e1 - e0));
        return (float) (t * t * (3.0 - 2.0 * t));
    }

    float baseSpeed (int i) { return tapeSpeed / (juce::MathConstants<float>::twoPi * turning[i].tapeRadius); }
}

struct TapeShtEditor::Scene
{
    double time = 0.0, waiting = 0.0, machineWaiting = 0.0;
    float startSpeed = 0.0f, radioAtStart = 0.0f;
    bool knobsAreBack = false;
    CodeWatcher::Values home {};

    std::unique_ptr<Film> tape, radio;
    std::unique_ptr<TapeMachine> bare;
    juce::Point<int> bareSpot;
    juce::Image below, picture, radioFrame;
    float overlay = 0.0f;                              // how much of the clip covers the window

    // How fast things run, as a multiple of their normal speed.
    float forward (double t) const
    {
        const float top = 6.2f / baseSpeed (0);
        return (startSpeed + (top - startSpeed) * std::pow (ease (0.6, 2.3, t), 1.6f)) * (1.0f - ease (4.6, tapeStill, t));
    }

    float turnsPerSecond (int i, double t) const
    {
        if (i >= numReels)
            return turning[i].direction * forward (t) * (1.0f - ease (snap, snap + 1.3, t)) * baseSpeed (i);
        if (t < pull)
            return turning[i].direction * forward (t) * baseSpeed (i);
        const float back = 5.6f * ease (pull, pull + 1.1, t) * (1.0f - ease (wound - 0.75, wound + 0.12, t));
        return -turning[i].direction * back * (i == 1 ? 1.12f : 1.0f);
    }

    static float shaking (double t)
    {
        double a = 1.3 * ease (pull + 0.4, pull + 1.2, t) * (1.0f - ease (wound - 0.7, wound, t));
        if (t < snap)
            a += 2.6 * ease (1.2, 2.35, t);
        else
            a += 15.0 * std::exp (-(t - snap) / 0.10) + 1.2 * (1.0f - ease (snap + 0.6, 4.6, t));
        if (t > wound - 0.08 && t < wound + 0.6)
            a += 5.0 * std::exp (-(t - wound + 0.08) / 0.07);
        return (float) a * 0.5f;                       // to panel pixels
    }
};

void TapeShtEditor::SceneRemover::operator() (Scene* s) const { delete s; }

CodeWatcher::Values TapeShtEditor::readCode() const
{
    auto get = [this] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };
    return { get (ParamIDs::warm), get (ParamIDs::color), get (ParamIDs::rust), get (ParamIDs::wobble), get (ParamIDs::aggression), get (ParamIDs::wobbleMode) };
}

void TapeShtEditor::putKnobsBack()
{
    if (scene == nullptr || scene->knobsAreBack)
        return;
    scene->knobsAreBack = true;
    const char* const ids[CodeWatcher::size] = { ParamIDs::warm, ParamIDs::color, ParamIDs::rust, ParamIDs::wobble, ParamIDs::aggression, ParamIDs::wobbleMode };
    for (size_t i = 0; i < CodeWatcher::size; ++i)
        if (auto* p = processor.apvts.getParameter (ids[i]))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (scene->home[i]));
            p->endChangeGesture();
        }
}

void TapeShtEditor::startScene()
{
    if (scene != nullptr)
        return;
    matchScreen();
    machine.matchScreen();

    scene.reset (new Scene());
    scene->home = watcher.whereTheyWere();
    scene->startSpeed = machine.getSpeed();
    scene->radioAtStart = radioThere;

    // Found: it stays from now on, even if the window is closed or the scene skipped.
    Secret::setFound();
    processor.radioWasFound();

    scene->tape  = std::make_unique<Film> (BinaryData::tape_m1v,  BinaryData::tape_m1vSize);
    scene->radio = std::make_unique<Film> (BinaryData::radio_m1v, BinaryData::radio_m1vSize);
    const auto type = juce::SoftwareImageType();
    const int across = juce::jmin (tapeW, face.getWidth()), down = juce::jmin (tapeH, face.getHeight());
    scene->below      = juce::Image (juce::Image::ARGB, across, down, true, type);
    scene->picture    = juce::Image (juce::Image::ARGB, across, down, true, type);
    scene->radioFrame = juce::Image (juce::Image::ARGB, (int) (radio.w * artDetail), (int) (radio.h * artDetail), true, type);

    // The machine without its tape, small, to go under the clip.
    const auto window = juce::SoftwareImageType().convert (juce::ImageFileFormat::loadFrom (BinaryData::windowbare_jpg, (size_t) BinaryData::windowbare_jpgSize))
                            .convertedToFormat (juce::Image::ARGB);
    const float s = (float) across / viewW;
    const auto shrink = juce::AffineTransform::scale (machineSize, machineSize, machineMiddle.x, machineMiddle.y);
    const auto area = juce::Rectangle<float> (Layout::machine.x, Layout::machine.y, Layout::machine.w, Layout::machine.h).transformedBy (shrink)
                          .translated (-viewX, -viewY).transformedBy (juce::AffineTransform::scale (s)).toNearestInt();
    scene->bare = std::make_unique<TapeMachine> (machine, window);
    scene->bare->setSize (area.getWidth(), area.getHeight());
    scene->bare->setView (s * machineSize, area.getPosition().toFloat().transformedBy (juce::AffineTransform::scale (1.0f / s).translated (viewX, viewY).followedBy (shrink.inverted())));
    scene->bare->matchScreen();
    scene->bare->prepareToBlur();
    scene->bareSpot = area.getPosition();
    machine.prepareToBlur();

    faceChanged = true;
    sceneLayer.setVisible (true);
    sceneLayer.toFront (false);
    startTimerHz (60);
}

void TapeShtEditor::stepScene (double seconds)
{
    if (scene == nullptr)
        return;

    auto& sc = *scene;
    // The machine and the tape move thirty times a second, like the reels always do. Only the
    // slow rise of the Radio gets every frame.
    sc.waiting += seconds;
    if (sc.time < rise && sc.waiting < 1.0 / tapeRate - 0.004)
        return;
    seconds = sc.waiting;
    sc.waiting = 0.0;

    const double before = sc.time, t = sc.time += seconds;
    if (t >= over)
    {
        endScene();
        return;
    }

    // The window may be resized or moved to another screen meanwhile.
    matchScreen();
    if (machine.matchScreen())
        machine.prepareToBlur();

    if (sc.radioAtStart > 0.0f && t < rise)
        radioThere = sc.radioAtStart * (1.0f - ease (0.0, 0.5, t));
    if (t >= knobsBack)
        putKnobsBack();
    refresh();

    // Knocks and rattles, in whole pixels of the screen: those are quick to draw and stay sharp.
    const float amount = Scene::shaking (t) * detail;
    const auto oldShake = shake;
    shake = { juce::roundToInt (amount * (float) (std::sin (t * 131.0) + 0.4 * std::sin (t * 307.0))),
              juce::roundToInt (amount * (float) (std::sin (t * 157.0 + 1.0) + 0.4 * std::sin (t * 283.0))) };

    // Before the tape snaps and after it is wound back in, the real machine is on show.
    const bool loose = t >= snap && t < wound;
    if (loose && before < snap)
        sc.bare->copyTurnsFrom (machine);
    if (! loose && before >= snap && before < wound)
        machine.copyTurnsFrom (*sc.bare);

    if (loose)
    {
        for (int i = 0; i < numTurning; ++i)
            sc.bare->turnBy (i, sc.turnsPerSecond (i, t) * (float) seconds, sc.turnsPerSecond (i, t) * shutter);

        const int frame = (int) ((t - snap) * tapeRate);
        const bool stillLying = t > tapeStill + 0.05 && t < pull && ! faceChanged;
        if (sc.tape->show (frame) && ! stillLying)
        {
            if (faceChanged)
            {
                shrinkFace (sc.below);
                faceChanged = false;
            }
            sc.bare->render();
            const auto& m = sc.bare->getPicture();
            const juce::Image::BitmapData from (m, juce::Image::BitmapData::readOnly);
            juce::Image::BitmapData to (sc.below, sc.bareSpot.x, sc.bareSpot.y, m.getWidth(), m.getHeight(), juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < m.getHeight(); ++y)
                std::memcpy (to.getLinePointer (y), from.getLinePointer (y), (size_t) m.getWidth() * 4);
            sc.tape->layOver (sc.below, sc.picture);
            sc.overlay = 1.0f;
            sceneLayer.setOpaque (true);
            sceneLayer.repaint();
        }
        return;
    }

    if (t < snap || t < wound + 0.15)
    {
        const float f = t < snap ? sc.forward (t) : 0.0f;
        for (int i = 0; i < numTurning; ++i)
            machine.turnBy (i, sc.turnsPerSecond (i, t) * (float) seconds, sc.turnsPerSecond (i, t) * shutter);
        machine.moveTape (tapeSpeed * f * (float) seconds, f);
        machine.render();
        machine.repaint (machine.getMovingArea());
    }
    else if (before < wound + 0.15)
    {
        machine.rest (true);
        machine.render();
        machine.repaint();
    }
    else if ((sc.machineWaiting += seconds) >= 1.0 / tapeRate - 0.004
             && machine.advance ((float) std::exchange (sc.machineWaiting, 0.0), songIsRolling(), processor.apvts.getRawParameterValue (ParamIDs::wobble)->load()))
    {
        machine.render();                              // the song goes on, and so does the tape
        machine.repaint (machine.getMovingArea());
    }

    if (oldShake != shake)
    {
        machine.setTransform (juce::AffineTransform::translation (knock()));
        repaint();
    }

    if (sc.overlay > 0.0f)
    {
        // The clip dissolves into the real window.
        sceneLayer.setOpaque (false);
        sc.overlay = 1.0f - ease (wound, wound + 0.25, t);
        sceneLayer.repaint();
        if (sc.overlay <= 0.0f)
        {
            sc.tape.reset();
            sc.bare.reset();
        }
    }

    if (t >= rise)
    {
        const bool fresh = sc.radio->show ((int) ((t - rise) * radioRate));
        if (fresh)
            sc.radio->copyTo (sc.radioFrame);
        if (fresh || t > settled)
            drawRadioFilm();
    }
}

// Puts the clip's frame into the corner, melting into the panel at its edges. At the very
// end it melts into the real controls.
void TapeShtEditor::drawRadioFilm()
{
    const float live = ease (settled, over, scene->time);
    radioThere = shownRadio[2] = live > 0.0f ? 1.0f : 0.0f;
    for (int i = 0; i < 2; ++i)
        shownRadio[i] = processor.apvts.getRawParameterValue (radioIds[i])->load();
    drawRadio();                                       // the plain panel, or the real knobs
    if (live < 1.0f)
        layFilmOnFace (scene->radioFrame, 1.0f - live);
}

void TapeShtEditor::endScene()
{
    if (scene == nullptr)
        return;
    putKnobsBack();
    const bool wasLoose = scene->time >= snap && scene->time < wound + 0.15;
    if (wasLoose && scene->bare != nullptr)
        machine.copyTurnsFrom (*scene->bare);
    scene.reset();

    shake = {};
    machine.setTransform ({});
    machine.rest (true);
    machine.render();
    sceneLayer.setVisible (false);
    sceneLayer.setOpaque (false);
    refresh();                                         // brings the Radio's knobs in
    repaint();
    startTimerHz (30);
}

void TapeShtEditor::SceneLayer::paint (juce::Graphics& g)
{
    const auto* sc = editor.scene.get();
    if (sc == nullptr || sc->overlay <= 0.0f)
        return;
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.setOpacity (sc->overlay);
    editor.drawKnocked (g, *this, sc->picture);
}

// Draws a picture over the whole component, knocked aside. The picture itself, standing still,
// fills the slivers left open at the edges.
void TapeShtEditor::drawKnocked (juce::Graphics& g, const juce::Component& c, const juce::Image& image) const
{
    const auto fit = juce::AffineTransform::scale ((float) c.getWidth() / (float) image.getWidth(), (float) c.getHeight() / (float) image.getHeight());
    if (! shake.isOrigin())
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.excludeClipRegion (c.getLocalBounds().toFloat().translated (knock().x, knock().y).getSmallestIntegerContainer().reduced (1));
        g.drawImageTransformed (image, fit);
    }
    g.drawImageTransformed (image, fit.translated (knock()));
}

juce::Point<float> TapeShtEditor::knock() const { return shake.toFloat() / screenScale; }
