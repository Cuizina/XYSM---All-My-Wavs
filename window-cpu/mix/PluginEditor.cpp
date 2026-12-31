#include "PluginEditor.h"
#include "BinaryData.h"
#include "Title.h"
#include "Logo.h"

using Align = juce::Justification;

juce::Font Look::font (float height)
{
    static const auto face = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf, BinaryData::MontserratSemiBold_ttfSize);
    return juce::Font (juce::FontOptions (face).withPointHeight (height));
}

static juce::Colour rgb (juce::uint32 c) { return juce::Colour (0xff000000 | c); }
static juce::String minus (const juce::String& s) { return s.replace ("-", juce::String::fromUTF8 ("\xe2\x88\x92")); }

static juce::String decibels (float v, bool plus)
{
    const auto text = juce::String (std::abs (v), 1);
    return minus ((v < -0.05f ? juce::String ("-") : plus && v > 0.05f ? juce::String ("+") : juce::String()) + text);
}

static juce::String pitch (float hz) { return hz < 1000 ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000, hz < 10000 ? 2 : 1) + " kHz"; }

// A gradient straight down (or across), with evenly spaced colors.
static juce::ColourGradient fade (Rect r, std::initializer_list<juce::Colour> colours, bool across = false)
{
    juce::ColourGradient g (*colours.begin(), r.getTopLeft(), *(colours.end() - 1), across ? r.getTopRight() : r.getBottomLeft(), false);
    int i = 0; for (auto c : colours) { if (i > 0 && i < (int) colours.size() - 1) g.addColour ((double) i / (double) (colours.size() - 1), c); ++i; }
    return g;
}

// Light around a shape: a few soft rings, each wider and fainter.
static void glow (juce::Graphics& g, Rect r, float corner, juce::Colour c, float reach, float strength)
{
    const int rings = juce::jlimit (3, 8, juce::roundToInt (reach));
    for (int i = rings; i > 0; --i)
    {
        const float by = reach * (float) i / (float) rings;
        g.setColour (c.withAlpha (strength / (float) rings)); g.fillRoundedRectangle (r.expanded (by), corner + by);
    }
}

static void card (juce::Graphics& g, Rect r)        // what the panel and the lists sit on
{
    for (int n = 6; n > 0; --n) { g.setColour (juce::Colours::black.withAlpha (0.08f)); g.fillRoundedRectangle (r.translated (0, 3).expanded ((float) n), 12 + (float) n); }
    g.setGradientFill (fade (r, { rgb (0x0b3a4e), rgb (0x06283a), rgb (0x07303f) })); g.fillRoundedRectangle (r, 12);
    g.setGradientFill (fade (r, { Look::edge, Look::line, rgb (0x6cc6d2) })); g.drawRoundedRectangle (r.reduced (0.5f), 12, 1.1f);
}

static void words (juce::Graphics& g, float x, float y, float size, const juce::String& text, juce::Colour c, Align align = Align::centred)       // around a middle line
{
    g.setColour (c); g.setFont (Look::font (size));
    const float left = align == Align::centred ? x - 150 : align == Align::centredRight ? x - 300 : x;
    g.drawText (text, Rect (left, y - 14, 300, 28), align, false);
}

//==============================================================================
Fader::Fader (Kind k, const juce::String& name, const juce::String& tells) : kind (k)
{
    setLookAndFeel (&*look);
    setName (name); setTitle (name); about = tells;
    setSliderStyle (k == across ? LinearHorizontal : LinearVertical);
    setTextBoxStyle (NoTextBox, true, 0, 0);
    setSliderSnapsToMousePosition (false);
    setRange (0, 1);
    setMouseCursor (k == across ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
}

void Fader::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float at = getPositionOfValue (getValue()), light = lit ? 1.0f : 0.35f;
    if (kind == across)
    {
        const auto track = r.withSizeKeepingCentre (r.getWidth(), 6);
        g.setColour (rgb (0x0b3447)); g.fillRoundedRectangle (track, 3);
        g.setColour (rgb (0x3f8295).withAlpha (light)); g.drawRoundedRectangle (track.reduced (0.5f), 3, 1);
        const auto cap = Rect (12, 19).withCentre ({ at, r.getCentreY() });
        if (lit) glow (g, cap, 4, Look::mint, 4, 0.3f);
        g.setGradientFill (lit ? fade (cap, { rgb (0x9fe6e6), rgb (0x6fc9cc), rgb (0x92f5e6) }) : fade (cap, { rgb (0x44778a), rgb (0x2c5c70) })); g.fillRoundedRectangle (cap, 4);
        g.setColour (Look::bright.withAlpha (0.7f * light)); g.drawRoundedRectangle (cap.reduced (0.5f), 4, 1);
        return;
    }
    const float k = kind == big ? 0.5f : 0.42f;
    const auto track = r.withSizeKeepingCentre (14 * k, r.getHeight() - 2);
    g.setColour (rgb (0x092b3d)); g.fillRoundedRectangle (track, 7 * k);
    g.setColour (rgb (0x2a5f75).withAlpha (0.9f)); g.drawRoundedRectangle (track.reduced (0.4f), 7 * k, 0.9f);

    const bool twoWay = getProperties().contains ("twoWay");       // up or down from 0 dB, which sits here
    const float zero = getPositionOfValue ((double) getProperties()["twoWay"]);
    const auto fill = twoWay ? track.withTop (std::min (at, zero)).withBottom (std::max (at, zero)) : track.withTop (at);
    if (fill.getHeight() > 1 && kind != big)       // Input, Mix and Output: the line stays dark and only the knob moves
    {
        const float round = twoWay ? 0.0f : 7 * k;
        if (lit) glow (g, fill, round, Look::mint, 6, 0.10f);
        g.setGradientFill (fade (fill, { rgb (0x8ccbd6), rgb (0x5295af), rgb (0x3f7f9b), rgb (0x5295af), rgb (0x8ccbd6) }, true)); g.setOpacity (light); g.fillRoundedRectangle (fill, round);
        g.setGradientFill ({ Look::mint.withAlpha (0.5f * light), 0, at, Look::mint.withAlpha (0.0f), 0, at + 90 * k, false }); g.fillRoundedRectangle (fill, round);
    }
    const auto cap = Rect (60 * k, 36 * k).withCentre ({ r.getCentreX(), at });
    const float corner = 8 * k;
    for (int n = 4; n > 0; --n) { g.setColour (juce::Colours::black.withAlpha (0.13f)); g.fillRoundedRectangle (cap.translated (0, 2 * k).expanded (k * (float) n), corner + k * (float) n); }
    g.setGradientFill (fade (cap, { rgb (0x4f859b), rgb (0x2d5e76), rgb (0x215468), rgb (0x256a7a), rgb (0x1c6c76), rgb (0x1e8084), lit ? rgb (0x2fb3a8) : rgb (0x24707c) })); g.fillRoundedRectangle (cap, corner);
    g.setGradientFill (fade (cap, { rgb (0x9ccbd8), rgb (0x5f9db0), rgb (0x63b4bd), rgb (0x9af0ea) })); g.drawRoundedRectangle (cap.reduced (0.6f), corner, 1.0f);
    const auto mark = cap.withSizeKeepingCentre (60 * k - 3.0f, 1.6f);
    g.setColour (Look::edge.withAlpha (0.25f)); g.fillRoundedRectangle (mark.expanded (0, 1), 2);
    g.setColour (Look::bright); g.fillRoundedRectangle (mark, 1);
}

void FlatLook::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool)
{
    g.setColour (Look::edge.withAlpha (over ? 1.0f : 0.75f));
    for (float i : { 0.15f, 0.42f, 0.69f }) g.drawLine ((float) w * i, (float) h, (float) w, (float) h * i, 1.2f);
}

juce::Slider::SliderLayout FlatLook::getSliderLayout (juce::Slider& s)
{
    const auto r = s.getLocalBounds();
    if (auto* f = dynamic_cast<Fader*> (&s)) return { f->kind == Fader::across ? r.reduced (6, 0) : r.reduced (0, f->kind == Fader::big ? 9 : 8), {} };
    return { r, {} };
}

//==============================================================================
SmallButton::SmallButton (Kind k, const juce::String& name, const juce::String& tells) : juce::Button (name), kind (k)
{
    setTitle (name); about = tells;
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void SmallButton::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f); const auto c = r.getCentre();
    const bool on = getToggleState();
    const juce::PathStrokeType round (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    if (kind == power)
    {
        const float k = r.getWidth() / 42.0f; const auto disc = r.reduced (1.5f * k);
        g.setGradientFill (on ? fade (disc, { rgb (0x04313d), rgb (0x03424b), rgb (0x07565a) }) : fade (disc, { rgb (0x062434), rgb (0x072c3c) })); g.fillEllipse (disc);
        if (over) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillEllipse (disc); }
        g.setColour (on ? colour.withAlpha (0.75f) : rgb (0x2c5a6c)); g.drawEllipse (disc, 1.3f);
        juce::Path p;
        p.addCentredArc (c.x, c.y + 0.8f * k, 8 * k, 8 * k, 0, 0.7f, juce::MathConstants<float>::twoPi - 0.7f, true);
        p.startNewSubPath (c.x, c.y - 9.5f * k); p.lineTo (c.x, c.y - 0.5f * k);
        if (on) { g.setColour (colour.withAlpha (0.2f)); g.strokePath (p, { 8 * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }); }
        g.setColour (on ? colour : Look::off); g.strokePath (p, { 2.8f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }
    else if (kind == solo)
    {
        const float k = r.getWidth() / 42.0f; const auto disc = r.reduced (1.5f * k);
        if (on) glow (g, disc, disc.getWidth() * 0.5f, colour, 5, 0.35f);
        if (on) { g.setColour (colour); g.fillEllipse (disc); } else { g.setGradientFill (fade (disc, { rgb (0x062434), rgb (0x072c3c) })); g.fillEllipse (disc); }
        if (over) { g.setColour (juce::Colours::white.withAlpha (on ? 0.15f : 0.06f)); g.fillEllipse (disc); }
        g.setColour (on ? Look::bright : over ? Look::edge : rgb (0x2c5a6c)); g.drawEllipse (disc, 1.3f);
        g.setColour (on ? Look::ink : over ? Look::words : Look::off.brighter (0.2f)); g.setFont (Look::font (13.5f)); g.drawText ("S", r, Align::centred, false);
    }
    else if (kind == automatic)
    {
        if (on) { g.setColour (colour.withAlpha (over ? 1.0f : 0.88f)); g.fillRoundedRectangle (r, 5); }
        else { g.setColour (rgb (0x052234)); g.fillRoundedRectangle (r, 5); g.setColour (over ? Look::edge : Look::line); g.drawRoundedRectangle (r.reduced (0.3f), 5, 1); }
        g.setColour (on ? Look::ink : over ? Look::words : Look::off); g.setFont (Look::font (8.2f)); g.drawText ("AUTO", r, Align::centred, false);
    }
    else if (kind == cross)
    {
        juce::Path p; p.startNewSubPath (c.x - 4.5f, c.y - 4.5f); p.lineTo (c.x + 4.5f, c.y + 4.5f); p.startNewSubPath (c.x + 4.5f, c.y - 4.5f); p.lineTo (c.x - 4.5f, c.y + 4.5f);
        g.setColour (over ? Look::change : Look::quiet); g.strokePath (p, round);
    }
    else
    {
        const bool busy = kind == again && progress < 1;
        g.setColour (kind == headphones && on ? Look::mint : rgb (0x052234).withAlpha (over ? 0.95f : 0.6f)); g.fillRoundedRectangle (r, 8);
        if (busy) { juce::Graphics::ScopedSaveState keep (g); g.reduceClipRegion (r.withWidth (r.getWidth() * progress).toNearestInt()); g.setColour (Look::mint.withAlpha (0.28f)); g.fillRoundedRectangle (r, 8); }
        g.setColour (busy ? Look::mint.withAlpha (0.8f) : over ? Look::line.brighter (0.3f) : rgb (0x23495a)); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
        const auto ink = kind == headphones && on ? Look::ink : kind == again && ! on ? Look::off.withAlpha (over ? 1.0f : 0.75f) : over || busy ? Look::name : rgb (0x93b9c5); g.setColour (ink);
        juce::Path p; const float x = r.getX() + 16;
        if (kind == again)
        {
            p.addCentredArc (x, c.y, 5.2f, 5.2f, 0, 0.9f, juce::MathConstants<float>::twoPi - 0.1f, true); g.strokePath (p, round);
            juce::Path tip; tip.addTriangle (x - 1.2f, c.y - 8.6f, x - 1.2f, c.y - 1.8f, x + 3.4f, c.y - 5.2f); g.fillPath (tip);
        }
        else if (kind == zoom)
        {
            p.addEllipse (x - 5.4f, c.y - 6, 8.4f, 8.4f); p.startNewSubPath (x + 1.8f, c.y + 1.2f); p.lineTo (x + 5.4f, c.y + 4.8f); g.strokePath (p, round);
        }
        else
        {
            p.addCentredArc (x, c.y + 0.5f, 5.6f, 5.6f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true); g.strokePath (p, round);
            for (float side : { -1.0f, 1.0f }) g.fillRoundedRectangle (Rect (3.4f, 6.4f).withCentre ({ x + side * 5.0f, c.y + 3.0f }), 1.4f);
        }
        g.setColour (ink); g.setFont (Look::font (10.8f)); g.drawText (busy ? juce::String ("Listening...") : getButtonText(), r.withTrimmedLeft (29), Align::centredLeft, false);
    }
}

Choice::Choice (juce::StringArray w, const juce::String& tells) : words (w) { about = tells; setTitle (w.joinIntoString (" or ")); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

void Choice::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f); const float each = r.getWidth() / (float) words.size();
    g.setColour (rgb (0x052234)); g.fillRoundedRectangle (r, 8); g.setColour (Look::line); g.drawRoundedRectangle (r, 8, 1);
    for (int i = 0; i < words.size(); ++i)
    {
        const auto cell = r.withX (r.getX() + each * (float) i).withWidth (each);
        if (i == picked) { g.setColour (colour); g.fillRoundedRectangle (cell.reduced (2.5f), 6); }
        g.setColour (i == picked ? Look::ink : Look::quiet); g.setFont (Look::font (10.8f)); g.drawText (words[i], cell, Align::centred, false);
    }
}

//==============================================================================
GainView::GainView (CleanerProcessor& p, const char* id, const juce::String& n, const juce::String& u, const juce::String& tells)
    : name (n), under (u), param (*p.apvts.getParameter (id)), gain (Fader::big, n, tells), attachment (p.apvts, id, gain)
{
    addAndMakeVisible (gain); gain.setBounds (26, 60, 32, 158);
}

void GainView::paint (juce::Graphics& g)
{
    words (g, 42, 14, 14.4f, name, Look::bright);
    words (g, 42, 42, 12, under == "AMOUNT" ? param.getCurrentValueAsText() : decibels ((float) gain.getValue(), true) + " dB", Look::words);
    words (g, 42, 226, 10.4f, under, Look::quiet);
}

//==============================================================================
void Moving::listen()
{
    for (int i = 0; i < size; ++i) work[(size_t) i] = ring[(size_t) ((at + i) % size)] * (float) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / size));
    std::fill (work.begin() + size, work.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);
}

void Moving::step (CleanerProcessor& p, double seconds, bool dragging)
{
    int fresh = 0; p.readSound ([&] (float v) { ring[(size_t) at] = v; at = (at + 1) % size; ++fresh; });
    const int now = p.beats; still = now == beats ? still + seconds : 0; beats = now;
    const bool quiet = still > 0.25;

    auto glide = [&] (float ms) { return seconds > 0 ? 1.0f - (float) std::exp (-seconds * 1000 / ms) : 1.0f; };
    // Down quickly enough to see a hit, back slowly enough to be calm.
    const float in = glide (45), out = glide (130);
    auto follow = [&] (float& v, float to) { v += (to - v) * (std::abs (to) > std::abs (v) ? in : out); };
    for (int i = 0; i < bandCount; ++i)
    {
        bands[i] = p.band (i); const auto& l = p.live[(size_t) i]; const auto& b = bands[i];
        const float gain = b.used && b.on ? b.gain : 0;
        follow (change[i], quiet ? 0 : l.change.load());
        bell[i] = gain + [&] { float d = bell[i] - gain; follow (d, quiet ? 0 : l.bell - gain); return std::abs (d) < 0.005f ? 0.0f : d; }();
        const float to = quiet ? -90.0f : l.level.load(); level[i] = to > level[i] ? to : level[i] + (to - level[i]) * glide (90);
    }
    // Far enough out to see every band. While a dot is dragged it only zooms out, so the graph never closes in under the mouse.
    float up = 0, down = 0; for (const auto& b : bands) if (b.used) { up = std::max ({ up, b.gain, b.gain + b.range }); down = std::min ({ down, b.gain, b.gain + b.range }); }
    fits = Graph::closest; while (fits > 0 && (up > (float) Graph::views[fits].top + 0.01f || down < (float) Graph::views[fits].bottom - 0.01f)) --fits;
    const int wanted = std::min (p.zoom.load(), fits); zoom = dragging ? std::min (zoom, wanted) : wanted;
    const auto to = Graph::scale (zoom); const float move = glide (70); scale.perDb += (to.perDb - scale.perDb) * move; scale.zero += (to.zero - scale.zero) * move;
    if (std::abs (to.perDb - scale.perDb) < 0.05f && std::abs (to.zero - scale.zero) < 0.3f) scale = to;

    for (int i = 0; i < Spectral::points; ++i) follow (cut[(size_t) i], quiet ? 0 : p.cut[(size_t) i].load (std::memory_order_relaxed));

    sinceLook += seconds;
    if (fresh > 0 && (sinceLook > 0.03 || seconds <= 0))
    {
        const float rise = glide (30), fall = 1.0f - (float) std::exp (-std::max (0.016, sinceLook) * 7); sinceLook = 0; listen();
        const float bin = (float) (std::max (8000.0, p.getSampleRate()) / size);
        for (int i = 0; i < columns; ++i)
        {
            const float f = Graph::hz (Graph::width * ((float) i + 0.5f) / columns), a = f * 0.965f / bin, b = std::max (a + 1.2f, f * 1.036f / bin);
            float sum = 0, all = 0;     // the average around this place, with bits of bins at both ends
            for (int k = (int) a; k <= (int) b && k < size / 2; ++k) { const float w = std::min (b, (float) k + 1) - std::max (a, (float) k); sum += w * work[(size_t) k] * work[(size_t) k]; all += w; }
            // Leaned by 4.5 dB per octave, so a balanced song looks about level.
            const float db = f < 20 ? -200 : 10 * std::log10 ((all > 0 ? sum / all : 0) * (16.0f / size / size) + 1.0e-12f) + 4.5f * std::log2 (f / 1000);
            auto& s = song[(size_t) i]; s = s < -150 ? db : s + (db - s) * (db > s ? std::max (0.35f, rise) : fall);
        }
    }
    else if (quiet) for (auto& s : song) s = std::max (-200.0f, s - (float) seconds * 60);
}

//==============================================================================
GraphView::GraphView (CleanerProcessor& p, Moving& m) : proc (p), moving (m) { setTitle ("Bands"); }

Point GraphView::place (Dot d) const
{
    const auto b = proc.band (d.band);
    const float db = d.ring ? b.gain : b.gain + b.range;
    return { Graph::x (b.freq), juce::jlimit (12.0f, Graph::height - 12, moving.scale.y (b.kind == bell ? db : db * 0.5f)) };     // a shelf is halfway at its frequency
}

GraphView::Dot GraphView::dotAt (Point p) const
{
    Dot best; float nearest = 17;
    for (int i = 0; i < bandCount; ++i)
    {
        const auto b = proc.band (i); if (! b.used) continue;
        for (bool ring : { false, true })
        {
            if (ring && ! (only() == i && std::abs (b.gain) > 0.05f)) continue;
            const float d = place ({ i, ring }).getDistanceFrom (p) + (ring ? 3.0f : has (i) ? -2.0f : 0.0f);
            if (d < nearest) { nearest = d; best = { i, ring }; }
        }
    }
    return best;
}

void GraphView::point (Dot d)
{
    if (hot == d) return;
    hot = d; setMouseCursor (d.band >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void GraphView::select (juce::uint32 which) { if (selected != which) { selected = which; if (onSelect) onSelect(); } }
int GraphView::only() const { if (count() == 1) for (int i = 0; i < bandCount; ++i) if (has (i)) return i; return -1; }

int GraphView::add (Point p)
{
    for (int i : { 4, 5, 0, 1, 2, 3 })
    {
        if (proc.band (i).used) continue;
        using namespace ParamIDs;
        const float hz = juce::jlimit (20.0f, 20000.0f, Graph::hz (p.x)); BandSettings b; b.freq = hz; b.kind = hz < 60 ? lowShelf : hz > 11000 ? highShelf : bell;
        const std::pair<const char*, float> all[] { { on, 1 }, { mode, dynamic }, { channel, stereo }, { kind, (float) b.kind }, { freq, hz }, { gain, 0 }, { range, b.range }, { width, b.width }, { sharp, b.sharp }, { sidechain, 0 }, { autoThreshold, 1 }, { autoAttack, 1 }, { autoRelease, 1 }, { used, 1 } };
        for (auto [id, v] : all) proc.put (i, id, v);
        select (1u << i);
        return i;
    }
    return -1;
}

void GraphView::mouseDown (const juce::MouseEvent& e)
{
    const auto d = dotAt (e.position); moved = boxing = false; wasSelected = d.band >= 0 && has (d.band);
    if (e.mods.isPopupMenu())
    {
        if (d.band >= 0) { if (! wasSelected) select (1u << d.band); if (onMenu) onMenu (d.band, e.position); }
        return;
    }
    if (d.band < 0) { before = e.mods.isShiftDown() ? selected : 0; box = { e.position, e.position }; boxing = true; if (! e.mods.isShiftDown() && e.getNumberOfClicks() < 2) select (0); return; }
    if (e.mods.isShiftDown() || e.mods.isCommandDown()) { select (selected ^ (1u << d.band)); return; }
    if (! wasSelected) select (1u << d.band);
    grabbed = d; point (d); offset = place (d).x - e.position.x; lastY = e.position.y; by = 0; started = d.ring ? proc.band (d.band).gain : proc.band (d.band).range;
    for (int i = 0; i < bandCount; ++i) ranges[i] = proc.band (i).range;
}

void GraphView::mouseDrag (const juce::MouseEvent& e)
{
    if (boxing)
    {
        box = { juce::jmin (e.position.x, (float) e.getMouseDownX()), juce::jmin (e.position.y, (float) e.getMouseDownY()), std::abs ((float) e.getDistanceFromDragStartX()), std::abs ((float) e.getDistanceFromDragStartY()) };
        juce::uint32 inside = before; for (int i = 0; i < bandCount; ++i) if (proc.band (i).used && box.expanded (4).contains (place ({ i }))) inside |= 1u << i;
        moved = moved || e.mouseWasDraggedSinceMouseDown(); if (moved) select (inside);
        return;
    }
    if (grabbed.band < 0 || (! moved && ! e.mouseWasDraggedSinceMouseDown())) return;

    using namespace ParamIDs;
    auto& p = proc.param (grabbed.band, freq);
    if (! moved)
    {
        moved = true;
        if (count() == 1) p.beginChangeGesture();
        for (int i = 0; i < bandCount; ++i) if (has (i)) proc.param (i, grabbed.ring ? gain : range).beginChangeGesture();
    }
    by += (lastY - e.position.y) / moving.scale.perDb * (proc.band (grabbed.band).kind == bell ? 1.0f : 2.0f); lastY = e.position.y;     // step by step, since the graph can zoom out on the way
    if (count() == 1)
    {
        p.setValueNotifyingHost (p.convertTo0to1 (juce::jlimit (20.0f, 20000.0f, Graph::hz (e.position.x + offset))));
        auto& g = proc.param (grabbed.band, grabbed.ring ? gain : range);
        g.setValueNotifyingHost (g.convertTo0to1 (juce::jlimit (lowest, highest, started + by)));
        return;
    }
    // Several: all by the same amount, and none past the end, so they keep their distance.
    float least = lowest - highest, most = highest - lowest; for (int i = 0; i < bandCount; ++i) if (has (i)) { least = std::max (least, lowest - ranges[i]); most = std::min (most, highest - ranges[i]); }
    const float all = juce::jlimit (least, most, by);
    for (int i = 0; i < bandCount; ++i) if (has (i)) { auto& g = proc.param (i, range); g.setValueNotifyingHost (g.convertTo0to1 (ranges[i] + all)); }
}

void GraphView::mouseUp (const juce::MouseEvent&)
{
    using namespace ParamIDs;
    if (grabbed.band >= 0 && moved)
    {
        if (count() == 1) proc.param (grabbed.band, freq).endChangeGesture();
        for (int i = 0; i < bandCount; ++i) if (has (i)) proc.param (i, grabbed.ring ? gain : range).endChangeGesture();
    }
    else if (grabbed.band >= 0 && wasSelected && count() > 1) select (1u << grabbed.band);       // a click on one of several picks just that one
    grabbed = {}; boxing = false; box = {};
}

void GraphView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const auto d = dotAt (e.position);
    if (d.band < 0) add (e.position); else proc.put (d.band, d.ring ? ParamIDs::gain : ParamIDs::range, d.ring ? 0.0f : BandSettings().range);
    boxing = false; grabbed = {};
}

void GraphView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto d = dotAt (e.position); const int i = d.band >= 0 ? d.band : only();
    if (i >= 0) proc.put (i, ParamIDs::width, juce::jlimit (0.2f, 4.0f, proc.band (i).width * std::exp2 ((w.isReversed ? -1.0f : 1.0f) * w.deltaY * 1.5f)));
}

static int way() { static const int w = juce::SystemStats::getEnvironmentVariable ("WAY", "2").getIntValue(); return w; }

// The same line with fewer points: leaves out those that sit within 1/50 of a pixel of a straight stretch.
static juce::Path thin (const std::vector<juce::Point<float>>& p)
{
    juce::Path line; line.startNewSubPath (p[0]); size_t from = 0;
    for (size_t to = 2; to <= p.size(); ++to)
    {
        bool straight = to < p.size() && to - from < 64;
        for (size_t i = from + 1; straight && i < to; ++i) straight = std::abs (p[from].y + (p[to].y - p[from].y) * (p[i].x - p[from].x) / (p[to].x - p[from].x) - p[i].y) < 0.02f;
        if (! straight) { from = to - 1; line.lineTo (p[from]); }
    }
    return line;
}

void GraphView::paint (juce::Graphics& g)
{
    static constexpr int step = 2, n = (int) Graph::width / step + 1;
    static const auto hz = [] { std::array<float, n> f; for (int i = 0; i < n; ++i) f[(size_t) i] = Graph::hz ((float) (i * step)); return f; }();
    using Curve = std::array<float, n>;
    const auto scale = moving.scale;
    if (way() == 0) return;
    [[maybe_unused]] auto line = [scale] (const Curve& c) { juce::Path p; p.preallocateSpace (n * 3 + 16); for (int i = 0; i < n; ++i) { const float y = scale.y (c[(size_t) i]); if (i == 0) p.startNewSubPath (0, y); else p.lineTo ((float) (i * step), y); } return p; };

    // What everything does together right now.
    Curve sum {};
    for (int b = 0; b < bandCount; ++b)
    {
        const auto& s = moving.bands[b]; if (! s.used || ! s.on || moving.bell[b] == 0) continue;
        for (int i = 0; i < n; ++i) sum[(size_t) i] += shapeDb (s, moving.bell[b], hz[(size_t) i]);
    }
    for (int i = 0; i < n; ++i)
    {
        const float x = (float) Spectral::perOctave * std::log2 (hz[(size_t) i] / 20.0f); if (x < 0) continue;
        const float at = std::min (x, (float) Spectral::points - 1.001f); const int k = (int) at;
        sum[(size_t) i] += moving.cut[(size_t) k] + (moving.cut[(size_t) k + 1] - moving.cut[(size_t) k]) * (at - (float) k);
    }

    {   // The song, quietly behind it: what comes in as a thin line, what goes out filled.
        constexpr int m = Moving::columns; const float wide = Graph::width / m, floor = Graph::height + 4;
        std::vector<Point> in, out; bool any = false;
        for (int i = 0; i < m; ++i)
        {
            const float x = ((float) i + 0.5f) * wide, db = moving.song[(size_t) i], did = sum[(size_t) std::min (n - 1, (int) (x / step))];
            auto y = [&] (float v) { return juce::jlimit (60.0f, floor, Graph::height - 28 - (v + 72) * 8.2f); };
            any = any || y (db) < floor;
            if (i == 0) { in.push_back ({ -4, y (db - did) }); out.push_back ({ -4, y (db) }); }
            in.push_back ({ x, y (db - did) }); out.push_back ({ x, y (db) });
        }
        in.push_back ({ Graph::width + 4, in.back().y }); out.push_back ({ Graph::width + 4, out.back().y });
        if (any)
        {
            g.setColour (rgb (0x1c515c).withAlpha (0.42f)); { auto area = thin (out); area.lineTo (Graph::width + 4, floor); area.lineTo (-4, floor); area.closeSubPath(); g.fillPath (area); }
            g.setColour (rgb (0x7fa9b5).withAlpha (0.28f)); g.strokePath (thin (in), juce::PathStrokeType (1));
            g.setColour (rgb (0xa9cbd4).withAlpha (0.45f)); g.strokePath (thin (out), juce::PathStrokeType (1.1f));
        }
    }

    juce::String bandsNow, dotsNow; bandsNow << scale.zero << " " << scale.perDb << " " << (int) selected << " " << proc.solo.load();
    for (const auto& s : moving.bands) if (s.used) bandsNow << "/" << (int) (&s - moving.bands) << " " << (int) s.on << " " << s.kind << " " << s.freq << " " << s.gain << " " << s.range << " " << s.width;
    dotsNow << bandsNow << "/" << hot.band << (int) hot.ring << " " << grabbed.band << (int) grabbed.ring << " " << (boxing ? box.toString() : juce::String());
    if (way() == 2) keep (g, areas, bandsNow, [this] (juce::Graphics& o) { paintAreas (o); }); else paintAreas (g);
    g.setColour (Look::edge.withAlpha (0.45f)); g.fillRect (Rect (0, scale.zero - 0.6f, Graph::width, 1.2f));
    std::vector<Point> all; all.reserve (n); for (int i = 0; i < n; ++i) all.push_back ({ (float) (i * step), scale.y (sum[(size_t) i]) });
    const auto now = thin (all);
    g.setColour (Look::edge.withAlpha (0.10f)); g.strokePath (now, juce::PathStrokeType (7)); g.strokePath (now, juce::PathStrokeType (4.5f));
    g.setColour (Look::bright); g.strokePath (now, juce::PathStrokeType (2.4f));

    if (way() == 2) keep (g, dots, dotsNow, [this] (juce::Graphics& o) { paintDots (o); }); else paintDots (g);
}

void GraphView::keep (juce::Graphics& g, Layer& l, const juce::String& now, const std::function<void (juce::Graphics&)>& draw) const
{
    const float k = g.getInternalContext().getPhysicalPixelScaleFactor(); const int w = juce::roundToInt (std::ceil (Graph::width * k)), h = juce::roundToInt (std::ceil (Graph::height * k));
    if (l.picture.getWidth() != w || l.picture.getHeight() != h || ! juce::exactlyEqual (k, l.scale) || l.then != now)
    {
        l.picture = juce::Image (juce::Image::ARGB, w, h, true); l.scale = k; l.then = now; juce::Graphics to (l.picture); to.addTransform (juce::AffineTransform::scale (k)); draw (to);
    }
    g.setOpacity (1); g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality); g.drawImageTransformed (l.picture, juce::AffineTransform::scale (1 / k));
}

// What only changes when a band does: how far each one can go.
void GraphView::paintAreas (juce::Graphics& g) const
{
    static constexpr int step = 2, n = (int) Graph::width / step + 1;
    static const auto hz = [] { std::array<float, n> f; for (int i = 0; i < n; ++i) f[(size_t) i] = Graph::hz ((float) (i * step)); return f; }();
    using Curve = std::array<float, n>; const auto scale = moving.scale;
    auto line = [scale] (const Curve& c) { std::vector<Point> p; p.reserve (n); for (int i = 0; i < n; ++i) p.push_back ({ (float) (i * step), scale.y (c[(size_t) i]) }); return thin (p); };
    // How far each band can go.
    const int one = only();
    for (int pass = 0; pass < 2; ++pass) for (int b = 0; b < bandCount; ++b)
    {
        const auto& s = moving.bands[b]; const bool picked = has (b); if (! s.used || picked != (pass == 1)) continue;
        Curve still {}, reach; for (int i = 0; i < n; ++i) { if (s.gain != 0) still[(size_t) i] = shapeDb (s, s.gain, hz[(size_t) i]); reach[(size_t) i] = shapeDb (s, s.gain + s.range, hz[(size_t) i]); }
        const float seen = (s.on ? 1.0f : 0.25f) * (proc.solo >= 0 && proc.solo != b ? 0.3f : 1.0f); const auto c = Look::bands[b];
        auto edge = line (reach), area = edge; for (int i = n; --i >= 0;) area.lineTo ((float) (i * step), scale.y (still[(size_t) i])); area.closeSubPath();
        g.setColour (c.withAlpha ((picked ? 0.46f : 0.26f) * seen)); g.fillPath (area);
        g.setColour (c.withAlpha ((picked ? 0.95f : 0.5f) * seen)); g.strokePath (edge, juce::PathStrokeType (picked ? 1.8f : 1.2f));
        if (s.gain != 0) { g.setColour (c.withAlpha ((picked ? 0.8f : 0.45f) * seen)); g.strokePath (line (still), juce::PathStrokeType (1.2f)); }
    }

}

void GraphView::paintDots (juce::Graphics& g) const
{
    const int one = only();
    for (int pass = 0; pass < 2; ++pass) for (int b = 0; b < bandCount; ++b)
    {
        const auto& s = moving.bands[b]; const bool picked = has (b); if (! s.used || picked != (pass == 1)) continue;
        const bool aside = proc.solo >= 0 && proc.solo != b;        // another band is soloed
        const auto c = (s.on ? Look::bands[b] : Look::off).withMultipliedAlpha (aside ? 0.35f : 1.0f); const auto at = place ({ b });
        const float r = (picked ? 12.0f : 9.5f) + (hot.band == b && ! hot.ring ? 1.0f : 0.0f);
        if (s.on) for (int i = 4; i > 0; --i) { g.setColour (c.withAlpha (0.10f)); g.fillEllipse (Rect (2 * r + 4 * (float) i, 2 * r + 4 * (float) i).withCentre (at)); }
        if (picked) { g.setColour (c); g.drawEllipse (Rect (34, 34).withCentre (at), 1.6f); }
        g.setColour (c); g.fillEllipse (Rect (2 * r, 2 * r).withCentre (at)); g.setColour (Look::bright); g.drawEllipse (Rect (2 * r, 2 * r).withCentre (at), 2);
        if (one == b && std::abs (s.gain) > 0.05f)      // the ring that moves the gain
        {
            const auto ring = Rect (15, 15).withCentre (place ({ b, true })).expanded (hot.ring && hot.band == b ? 1.5f : 0);
            g.setColour (Look::well); g.fillEllipse (ring); g.setColour (c); g.drawEllipse (ring, 2.6f);
        }
    }

    const int told = grabbed.band >= 0 ? grabbed.band : hot.band;       // where the dot is, while the mouse is on it
    if (told >= 0 && moving.bands[told].used)
    {
        const auto& s = moving.bands[told]; const bool ring = grabbed.band >= 0 ? grabbed.ring : hot.ring; const auto at = place ({ told, ring });
        const Rect tag = Rect (140, 24).withCentre ({ juce::jlimit (112.0f, Graph::width - 76, at.x), at.y > 46 ? at.y - 33 : at.y + 33 });
        g.setColour (rgb (0x052234).withAlpha (0.92f)); g.fillRoundedRectangle (tag, 7); g.setColour (Look::bands[told].withAlpha (0.7f)); g.drawRoundedRectangle (tag, 7, 1);
        g.setColour (Look::words); g.setFont (Look::font (11)); g.drawText (pitch (s.freq) + "    " + decibels (ring ? s.gain : s.range, true) + " dB", tag, Align::centred, false);
    }
    if (boxing && (box.getWidth() > 2 || box.getHeight() > 2)) { g.setColour (Look::mint.withAlpha (0.10f)); g.fillRect (box); g.setColour (Look::change.withAlpha (0.7f)); g.drawRect (box, 1.1f); }
}

//==============================================================================
PanelView::PanelView (CleanerProcessor& p, Moving& m)
    : power (SmallButton::power, "Band on", "Turns this band on or off."), solo (SmallButton::solo, "Solo", "Solo: hear only the part of the sound this band works on. Click another band to hear that one."), close (SmallButton::cross, "Close", ""),
      autoThreshold (SmallButton::automatic, "Automatic threshold", "Sets the threshold from what it heard in your song, and moves it along with the band."),
      autoAttack (SmallButton::automatic, "Automatic attack", "Picks the attack from where the band sits: slow for lows, fast for highs. Sudden hits get more room."),
      autoRelease (SmallButton::automatic, "Automatic release", "Picks the release from where the band sits: slow for lows, fast for highs."),
      mode ({ "Dynamic", "Spectral" }, "Dynamic turns the whole area down when it gets loud. Spectral only turns down what sticks out in it."),
      channel ({ "Stereo", "Mid", "Side" }, "Stereo is everything, Mid is the center of the mix, Side is only what is wide."),
      follows ({ "This track", "Sidechain" }, "What makes the band move: how loud this track gets, or another track that you pick in the Side Chain menu."),
      gain (Fader::small, "Gain", "Turns this part of the sound up or down, all the time, like a normal EQ."),
      range (Fader::small, "Range", "How far the band can move when it gets loud. Below the middle it dips, above it lifts."),
      threshold (Fader::small, "Threshold", "Lower catches more. The band starts to work when its meter goes over this line."),
      width (Fader::across, "Width", "How much of the sound around it the band takes along."),
      sharp (Fader::across, "Sharpness", "How narrow the cuts of a Spectral band are. Low is smooth and wide, high picks out single tones."),
      attack (Fader::across, "Attack", "How quickly the band moves when the sound gets loud. Double-click for automatic."),
      release (Fader::across, "Release", "How quickly it comes back after. Double-click for automatic."),
      proc (p), moving (m)
{
    using namespace ParamIDs;
    knobs = { { &gain, ParamIDs::gain, nullptr, {} }, { &range, ParamIDs::range, nullptr, {} }, { &threshold, ParamIDs::threshold, ParamIDs::autoThreshold, {} }, { &width, ParamIDs::width, nullptr, {} },
              { &sharp, ParamIDs::sharp, nullptr, {} }, { &attack, ParamIDs::attack, ParamIDs::autoAttack, {} }, { &release, ParamIDs::release, ParamIDs::autoRelease, {} } };
    for (auto* f : { &gain, &range }) f->getProperties().set ("twoWay", -lowest / (highest - lowest));
    for (auto& k : knobs)
    {
        addAndMakeVisible (*k.fader);
        const char *id = k.id, *automatic = k.automatic; auto* f = k.fader;
        f->onDragStart = [this, id] { param (id).beginChangeGesture(); };
        f->onDragEnd = [this, id] { param (id).endChangeGesture(); };
        f->onValueChange = [this, id, automatic, f] { param (id).setValueNotifyingHost ((float) f->getValue()); if (automatic != nullptr) proc.put (band, automatic, 0); refresh(); };
        f->onReset = [this, id, automatic] { if (automatic != nullptr) proc.put (band, automatic, 1); else { auto& q = param (id); proc.put (band, id, juce::String (id) == ParamIDs::gain ? 0.0f : juce::String (id) == ParamIDs::range ? BandSettings().range : juce::String (id) == ParamIDs::sharp ? BandSettings().sharp : juce::String (id) == ParamIDs::width ? BandSettings().width : q.convertFrom0to1 (q.getDefaultValue())); } refresh(); };
    }
    auto flip = [this] (SmallButton& b, const char* id, juce::Slider* f, const char* value)
    {
        addAndMakeVisible (b);
        b.onClick = [this, id, f, value] { const bool was = param (id).getValue() > 0.5f; if (was && f != nullptr) { auto& q = param (value); proc.put (band, value, q.convertFrom0to1 ((float) f->getValue())); } proc.put (band, id, was ? 0.0f : 1.0f); refresh(); };
    };
    flip (power, on, nullptr, nullptr); flip (autoThreshold, ParamIDs::autoThreshold, &threshold, ParamIDs::threshold);     // off automatic, it stays where it was
    flip (autoAttack, ParamIDs::autoAttack, &attack, ParamIDs::attack); flip (autoRelease, ParamIDs::autoRelease, &release, ParamIDs::release);
    addAndMakeVisible (close); addAndMakeVisible (mode); addAndMakeVisible (channel); addAndMakeVisible (follows); addAndMakeVisible (solo);
    solo.onClick = [this] { proc.solo = proc.solo == band ? -1 : band; refresh(); };
    mode.onPick = [this] (int i) { proc.put (band, ParamIDs::mode, (float) i); refresh(); };
    channel.onPick = [this] (int i) { proc.put (band, ParamIDs::channel, (float) i); refresh(); };
    follows.onPick = [this] (int i) { proc.put (band, ParamIDs::sidechain, (float) i); refresh(); };

    setSize (980, 172);
    power.setBounds (47, 15, 38, 38); solo.setBounds (87, 15, 38, 38); mode.setBounds (134, 20, 156, 28); channel.setBounds (20, 72, 270, 28); follows.setBounds (20, 124, 270, 28); close.setBounds (948, 8, 24, 24);
    auto upright = [] (Fader& f, int x) { f.setBounds (x - 15, 32, 30, 108); };
    upright (gain, 352); upright (range, 430); upright (threshold, 508);
    autoThreshold.setBounds (556, 145, 36, 16);
    auto flat = [] (Fader& f, int x, int y) { f.setBounds (x - 6, y - 11, 162, 22); };
    flat (width, 632, 66); flat (sharp, 808, 66); flat (attack, 632, 134); flat (release, 808, 134);
    autoAttack.setBounds (677, 104, 36, 16); autoRelease.setBounds (860, 104, 36, 16);
}

void PanelView::show (int which)
{
    band = which; setVisible (which >= 0); if (proc.solo >= 0) proc.solo = which;       // solo goes along to the band that is clicked, and ends when none is
    if (which < 0) return;
    for (auto* b : { &power, &solo, &autoThreshold, &autoAttack, &autoRelease }) b->colour = Look::bands[band];
    refresh(); repaint();
}

void PanelView::refresh()
{
    if (band < 0) return;
    now = proc.band (band); bool changed = false;
    for (auto& k : knobs)
    {
        auto& p = param (k.id); float v = p.getValue();
        const bool automatic = k.automatic != nullptr && param (k.automatic).getValue() > 0.5f;
        if (automatic) v = p.convertTo0to1 (juce::jlimit (p.getNormalisableRange().start, p.getNormalisableRange().end, k.fader == &threshold ? proc.live[(size_t) band].threshold.load() : k.fader == &attack ? usualAttack (now) : usualRelease (now)));
        if (! k.fader->isMouseButtonDown() && std::abs (k.fader->getValue() - v) > 1.0e-4) k.fader->setValue (v, juce::dontSendNotification);
        const bool lit = now.on && (k.fader != &sharp || now.mode == spectral); if (k.fader->lit != lit) { k.fader->lit = lit; k.fader->repaint(); }
        const float real = p.convertFrom0to1 (k.fader->isMouseButtonDown() ? p.getValue() : v);
        const auto text = k.fader == &gain || k.fader == &range ? decibels (real, true) + " dB" : k.fader == &threshold ? minus (juce::String (juce::roundToInt (real))) + " dB"
                        : k.fader == &attack ? juce::String (real, real < 10 ? 1 : 0) + " ms" : k.fader == &release ? juce::String (juce::roundToInt (real)) + " ms"
                        : p.getText (p.convertTo0to1 (real), 0);
        if (text != k.text) { k.text = text; changed = true; }
    }
    for (auto [b, on] : { std::pair { &power, now.on }, { &solo, proc.solo == band }, { &autoThreshold, now.autoThreshold }, { &autoAttack, now.autoAttack }, { &autoRelease, now.autoRelease } })
        if (b->getToggleState() != on) b->setToggleState (on, juce::dontSendNotification);
    mode.show (now.mode, Look::bands[band]); channel.show (now.channel, Look::bands[band]); follows.show (now.sidechain ? 1 : 0, Look::bands[band]);
    if (changed) repaint(); else repaint (528, 30, 24, 112);
}

void PanelView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (6, 4).withTrimmedBottom (4).expanded (6, 4); const auto c = Look::bands[std::max (0, band)];
    g.setGradientFill (fade (r, { rgb (0x0b3a4e), rgb (0x06283a), rgb (0x07303f) })); g.fillRoundedRectangle (r, 12);
    g.setGradientFill (fade (r, { Look::edge, Look::line, rgb (0x6cc6d2) })); g.drawRoundedRectangle (r.reduced (0.5f), 12, 1.1f);
    if (now.on) glow (g, Rect (18, 18).withCentre ({ 31, 34 }), 9, c, 6, 0.4f);
    g.setColour (now.on ? c : Look::off); g.fillEllipse (Rect (18, 18).withCentre ({ 31, 34 }));
    g.setColour (Look::line.withAlpha (0.45f)); for (float x : { 310.0f, 472.0f, 608.0f }) g.fillRect (Rect (x, 20, 1, 130));

    auto text = [this] (const Fader& f) { for (auto& k : knobs) if (k.fader == &f) return k.text; return juce::String(); };
    const float seen = now.on ? 1.0f : 0.5f; const auto quiet = Look::quiet.withAlpha (seen), bright = Look::words.withAlpha (seen);
    words (g, 352, 20, 10.4f, "Gain", quiet); words (g, 352, 153, 11.5f, text (gain), bright);
    words (g, 430, 20, 10.4f, "Range", quiet); words (g, 430, 153, 11.5f, text (range), bright);
    words (g, 540, 20, 10.4f, "Threshold", quiet); words (g, 518, 153, 11.5f, text (threshold), bright);
    struct Row { const Fader& f; const char* name; float x, y; };
    for (const auto& w : { Row { width, "Width", 632, 44 }, { sharp, "Sharpness", 808, 44 }, { attack, "Attack", 632, 112 }, { release, "Release", 808, 112 } })
    {
        const float a = &w.f == &sharp && now.mode != spectral ? 0.4f : 1.0f;
        words (g, w.x, w.y, 10.4f, w.name, quiet.withMultipliedAlpha (a), Align::centredLeft); words (g, w.x + 150, w.y, 10.8f, text (w.f), bright.withMultipliedAlpha (a), Align::centredRight);
    }

    // The band's own level next to the threshold, on the same scale.
    const Rect tube (534, 40, 12, 92); auto y = [&] (float db) { return tube.getY() + tube.getHeight() * juce::jlimit (0.0f, 1.0f, -db / 60); };
    g.setColour (rgb (0x04202f)); g.fillRoundedRectangle (tube, 4);
    if (band >= 0)
    {
        const float line = y ((float) (threshold.getValue() * 60 - 60)), top = y (moving.level[band]);
        juce::Graphics::ScopedSaveState keep (g); juce::Path shape; shape.addRoundedRectangle (tube.reduced (1), 3); g.reduceClipRegion (shape);
        g.setColour (c.withAlpha (0.45f * seen)); g.fillRect (tube.withTop (std::max (line, top)));
        g.setColour (c.withAlpha (seen)); if (top < line) g.fillRect (tube.withTop (top).withBottom (line));
        g.setColour (Look::bright); g.fillRect (Rect (tube.getX(), line - 0.7f, tube.getWidth(), 1.4f));
    }
    g.setColour (rgb (0x2a6379)); g.drawRoundedRectangle (tube, 4, 1);
    for (int db : { 0, -20, -40, -60 }) { g.setColour (Look::quiet.withAlpha (0.6f)); g.fillRect (Rect (550, y ((float) db) - 0.5f, 4, 1)); words (g, 558, y ((float) db), 8.5f, minus (juce::String (db)), quiet, Align::centredLeft); }
}

//==============================================================================
float ListView::heightOf (const std::vector<Row>& all, float h) { float sum = 12; for (auto& r : all) sum += r.text.isEmpty() ? 11 : h; return sum; }

void ListView::open (std::vector<Row> all, Rect where, float h, juce::Colour c) { rows = std::move (all); place = where; rowHeight = h; colour = c; hot = -1; setVisible (true); toFront (false); repaint(); }

Rect ListView::rowPlace (int which) const
{
    float y = place.getY() + 6; for (int i = 0; i < which; ++i) y += rows[(size_t) i].text.isEmpty() ? 11 : rowHeight;
    return { place.getX() + 6, y, place.getWidth() - 12, rows[(size_t) which].text.isEmpty() ? 11 : rowHeight };
}

int ListView::rowAt (Point p) const { for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i].text.isNotEmpty() && rowPlace (i).contains (p)) return i; return -1; }

void ListView::mouseUp (const juce::MouseEvent& e)
{
    const int row = rowAt (e.position);
    if (row >= 0 || ! place.contains (e.position)) setVisible (false);
    if (row >= 0 && onPick) onPick (rows[(size_t) row].id);
}

void ListView::paint (juce::Graphics& g)
{
    card (g, place);
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const auto r = rowPlace (i); const auto& row = rows[(size_t) i];
        if (row.text.isEmpty()) { g.setColour (Look::line); g.fillRect (Rect (r.getX() + 8, r.getCentreY() - 0.5f, r.getWidth() - 16, 1)); continue; }
        if (i == hot) { g.setColour (Look::mint.withAlpha (0.16f)); g.fillRoundedRectangle (r, 7); }
        if (row.ticked) { g.setColour (colour); g.fillEllipse (Rect (6, 6).withCentre ({ r.getX() + 13, r.getCentreY() })); }
        g.setColour (i == hot ? Look::change : Look::name); g.setFont (Look::font (rowHeight > 30 ? 13.5f : 12.5f)); g.drawText (row.text, r.withTrimmedLeft (26), Align::centredLeft, false);
        g.setColour (Look::quiet.withAlpha (0.8f)); g.setFont (Look::font (11.2f)); g.drawText (row.side, r.withTrimmedRight (12), Align::centredRight, false);
    }
}

//==============================================================================
PresetBox::PresetBox (CleanerProcessor& p) : proc (p) { setTitle ("Preset"); setMouseCursor (juce::MouseCursor::PointingHandCursor); about = "Starting points. The first five are for one problem, the last two for the whole mix."; }

void PresetBox::mouseDown (const juce::MouseEvent& e)
{
    const int now = proc.preset, side = sideAt (e.x);
    if (side == middle) { if (onOpen) onOpen(); return; }
    proc.usePreset (now < 0 ? (side == next ? 0 : presetCount - 1) : (now + side + presetCount) % presetCount);
    if (onPick) onPick();
    refresh();
}

void PresetBox::refresh()
{
    const int now = proc.preset; const bool moved = proc.presetChanged();
    if (now != shown || moved != changed) { shown = now; changed = moved; repaint(); }
}

void PresetBox::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (rgb (0x052234).withAlpha (hot == none ? 0.55f : 0.9f)); g.fillRoundedRectangle (r, 9);
    g.setColour (rgb (0x23495a)); g.drawRoundedRectangle (r, 9, 1.0f);
    for (float side : { -1.0f, 1.0f })
    {
        const float x = r.getCentreX() + side * (r.getWidth() * 0.5f - 18), y = r.getCentreY();
        juce::Path arrow; arrow.startNewSubPath (x - side * 2.3f, y - 4.2f); arrow.lineTo (x + side * 2.3f, y); arrow.lineTo (x - side * 2.3f, y + 4.2f);
        g.setColour (hot == (int) side ? Look::name : Look::off); g.strokePath (arrow, { 1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }
    g.setColour (hot == middle ? Look::name : rgb (0x93b9c5)); g.setFont (Look::font (13));
    g.drawText (shown < 0 ? juce::String ("Presets") : juce::String (presets[shown].name) + (changed ? " *" : ""), r.reduced (34, 0), Align::centred, false);
}

//==============================================================================
void CleanerEditor::Backdrop::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    juce::ColourGradient deep (rgb (0x07263c), 0, 0, rgb (0x043042), 0, r.getBottom(), false);
    deep.addColour (0.06, rgb (0x041a2d)); deep.addColour (0.3, rgb (0x031625)); deep.addColour (0.8, rgb (0x031424)); deep.addColour (0.93, rgb (0x031d30));
    g.setGradientFill (deep); g.fillAll();
    auto pool = [&] (juce::Colour c, float x, float y, float reach)      // soft light on the background
    { g.setGradientFill ({ c, x, y, c.withAlpha (0.0f), x + reach, y, true }); g.fillEllipse (x - reach, y - reach, reach * 2, reach * 2); };
    pool (rgb (0x0b4a86).withAlpha (0.16f), 0, 520, 420); pool (rgb (0x0b4a86).withAlpha (0.18f), r.getRight(), 330, 460);
    pool (rgb (0x0b7f8c).withAlpha (0.16f), 300, 860, 330); pool (rgb (0x0b7f8c).withAlpha (0.14f), 760, 870, 330);
    g.setColour (Look::edge.withAlpha (0.10f)); g.drawRect (r, 1.5f);

    g.setColour (Look::name);
    const float k = 0.053f; const auto place = juce::AffineTransform::scale (k).translated (20, 15);
    auto fill = [&] (const char* outline, float right) { auto p = juce::Drawable::parseSVGPath (outline); p.setUsingNonZeroWinding (false); g.fillPath (p, juce::AffineTransform::translation (right, 0).followedBy (place)); };
    fill (Title::outline, 0); fill (Title::ending, Title::endingAt);
    const auto drips = juce::Drawable::parseSVGPath (Title::drips);
    g.strokePath (juce::Drawable::parseSVGPath (Title::strokes), { Title::pen * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }, place);
    g.strokePath (drips, { Title::drip * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }, place);
    for (juce::Path::Iterator i (drips); i.next();) if (i.elementType == juce::Path::Iterator::lineTo) g.fillEllipse (Rect (Title::drop, Title::drop).withCentre ({ i.x1, i.y1 }).transformedBy (place));

    auto mark = juce::Drawable::parseSVGPath (Logo::outline); mark.setUsingNonZeroWinding (false);
    g.setColour (rgb (0x569eac)); g.fillPath (mark, mark.getTransformToScaleToFit (1145, 768, 111, 20, true, Align::centredRight));
}

void CleanerEditor::GraphBack::paint (juce::Graphics& g)
{
    const Rect r (0, 0, Graph::width, Graph::height); juce::Path shape; shape.addRoundedRectangle (r, 13); g.reduceClipRegion (shape);
    g.setGradientFill (fade (r, { rgb (0x032d38), rgb (0x011e27), rgb (0x001a21), rgb (0x001a21), rgb (0x001c23) })); g.fillRect (r);
    g.setColour (Look::grid);
    for (float f : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f }) g.fillRect (Rect (Graph::x (f), 0, 1, Graph::height));
    lines ([&] (int d, float y) { if (d != 0) g.fillRect (Rect (Graph::scaleWidth, y, Graph::width, 1)); });
}

void CleanerEditor::GraphFront::paint (juce::Graphics& g)
{
    const Rect r = Rect (0, 0, Graph::width, Graph::height).translated (2, 2);
    {
        juce::Graphics::ScopedSaveState keep (g); juce::Path shape; shape.addRoundedRectangle (r, 13); g.reduceClipRegion (shape);
        g.addTransform (juce::AffineTransform::translation (2, 2));
        g.setColour (Look::well.withAlpha (0.55f)); g.fillRect (Rect (0, 0, Graph::scaleWidth, Graph::height));
        g.setColour (Look::well.withAlpha (0.6f)); g.fillRect (Rect (0, Graph::height - Graph::wordsHeight, Graph::width, Graph::wordsHeight));
        lines ([&] (int d, float y) { words (g, 19, y, 11.5f, (d > 0 ? "+" : "") + minus (juce::String (d)), Look::words); });
        for (int f : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 }) words (g, Graph::x ((float) f), Graph::height - 14, 11, f < 1000 ? juce::String (f) : juce::String (f / 1000) + "k", Look::quiet);
    }
    // One gradual fade: clear at the bottom, dimmer up the sides, faint but there at the top.
    const juce::ColourGradient edge (rgb (0x4fbfc0).withAlpha (0.38f), 0, 2, rgb (0x5ff0de), 0, 2 + Graph::height, false);
    auto soft = edge; soft.multiplyOpacity (0.28f);
    g.setGradientFill (soft); g.drawRoundedRectangle (r.reduced (1.5f), 11.5f, 3); g.setGradientFill (edge); g.drawRoundedRectangle (r, 13, 1.4f);
}

void CleanerEditor::Bubble::paint (juce::Graphics& g)
{
    card (g, getLocalBounds().toFloat().reduced (8));
    g.setColour (Look::mint); g.setFont (Look::font (13.5f)); g.drawText ("What listening does", 26, 20, 370, 20, Align::centredLeft, false);
    const std::pair<const char*, const char*> lines[] {
        { "", "It fits the thresholds to your song, so you don't have to." },
        { "Off", "The bands start from settings that suit most mixes." },
        { "On", "Play your loudest part. It hears how loud each band gets for 6 seconds, sets every AUTO threshold to match, and keeps it there." },
        { "Again", "Click Listen again if your mix changes." } };
    float y = 44;
    for (auto [name, tells] : lines)
    {
        const bool named = *name != 0; const float left = named ? 74.0f : 26.0f, tall = juce::String (tells).length() > 80 ? 50.0f : 20.0f; g.setFont (Look::font (11.4f));
        g.setColour (Look::name); g.drawText (name, Rect (26, y, 48, 20), Align::centredLeft, false);
        juce::AttributedString s; s.setJustification (Align::topLeft); s.append (tells, Look::font (11.4f), Look::quiet); s.setLineSpacing (2); s.draw (g, Rect (left, y + 3, 398 - left, tall)); y += tall + 4;
    }
}

void CleanerEditor::Hint::paint (juce::Graphics& g) { g.setColour (Look::quiet.withAlpha (0.8f)); g.setFont (Look::font (12)); g.drawFittedText (text, getLocalBounds(), Align::centred, 1, 0.8f); }

CleanerEditor::CleanerEditor (CleanerProcessor& p)
    : AudioProcessorEditor (p), proc (p), graph (p, moving), panel (p, moving),
      input (p, ParamIDs::input, "Input", "GAIN", "How loud the song goes in. Louder pushes more into the bands."),
      mix (p, ParamIDs::mix, "Mix", "AMOUNT", "How much of the cleaned sound you hear. At 0% the song is untouched."),
      output (p, ParamIDs::output, "Output", "GAIN", "How loud it comes out."),
      listens (SmallButton::power, "Listening", "Turns listening on or off."),
      again (SmallButton::again, "Listen", "Play the loudest part of your song and click this. It listens for 6 seconds and sets every automatic threshold."),
      difference (SmallButton::headphones, "Hear what it takes out", "Plays only the part that is being cleaned away."),
      zoom (SmallButton::zoom, "Zoom", "Zooms the graph in, to see small dips better. It zooms out by itself when a band needs more room."),
      presetBox (p), differenceAttachment (p.apvts, ParamIDs::difference, difference)
{
    setLookAndFeel (&*look);
    addAndMakeVisible (page); page.setSize (designWidth, designHeight);
    page.addAndMakeVisible (backdrop); backdrop.setBounds (page.getLocalBounds()); backdrop.setOpaque (true);
    setOpaque (true);
    page.addAndMakeVisible (back); back.setBounds (88, 90, (int) Graph::width, (int) Graph::height);
    page.addAndMakeVisible (graph); graph.setBounds (back.getBounds());
    page.addAndMakeVisible (front); front.setBounds (back.getBounds().expanded (2));
    for (auto* c : std::initializer_list<juce::Component*> { &backdrop, &back, &front }) { c->setInterceptsMouseClicks (false, false); c->setBufferedToImage (true); }
    page.addAndMakeVisible (hint); hint.setBounds (445, 766, 691, 28); hint.setInterceptsMouseClicks (false, false);
    page.addAndMakeVisible (input); input.setBounds (0, 512, 84, 240);
    page.addAndMakeVisible (mix); mix.setBounds (1204, 266, 84, 240);
    page.addAndMakeVisible (output); output.setBounds (1204, 512, 84, 240);
    page.addAndMakeVisible (again); again.setBounds (121, 766, 122, 27); page.addAndMakeVisible (listens); listens.setBounds (88, 766, 27, 27);
    page.addAndMakeVisible (difference); difference.setBounds (251, 766, 186, 27); difference.setClickingTogglesState (true);
    page.addAndMakeVisible (zoom); zoom.setBounds (88 + (int) Graph::width - 116, 100, 104, 25);
    zoom.onClick = [this] { const int next = moving.zoom + 1; proc.zoom = next > moving.fits ? Graph::usual : next; };
    page.addAndMakeVisible (presetBox); presetBox.setBounds (525, 29, 238, 31);
    page.addChildComponent (panel); panel.setTopLeftPosition (88 + 66, 550);
    page.addChildComponent (bubble); bubble.setBounds (88, 574, 424, 184); bubble.setInterceptsMouseClicks (false, false);
    page.addChildComponent (list); list.setBounds (page.getLocalBounds());

    again.onClick = [this] { proc.listen(); };
    listens.onClick = [this] { if (proc.listens) proc.listens = false; else proc.listen(); };
    panel.close.onClick = [this] { graph.select (0); };
    graph.onSelect = [this] { panel.show (graph.only()); unplaced = true; };
    graph.onMenu = [this] (int band, Point at) { openBand (band, at + graph.getPosition().toFloat()); };
    presetBox.onOpen = [this] { openPresets(); };
    presetBox.onPick = [this] { graph.select (0); };

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) designWidth / designHeight);
    setResizeLimits (773, 480, 2576, 1600);
    setSize (1030, 640);
    step (0);
    startTimerHz (60);
}

CleanerEditor::~CleanerEditor() { stopTimer(); proc.solo = -1; setLookAndFeel (nullptr); }
void CleanerEditor::paint (juce::Graphics& g) { g.fillAll (Look::window); }
void CleanerEditor::resized() { page.setTransform (juce::AffineTransform::scale ((float) getWidth() / designWidth)); }

void CleanerEditor::openPresets()
{
    std::vector<ListView::Row> rows;
    for (int i = 0; i < presetCount; ++i) { if (i == presetsForOneThing) rows.push_back ({}); rows.push_back ({ presets[i].name, presets[i].style, i == proc.preset, i }); }
    list.onPick = [this] (int i) { proc.usePreset (i); graph.select (0); presetBox.refresh(); };
    list.open (rows, { 480, 68, 328, ListView::heightOf (rows, 33) }, 33, Look::mint);
}

void CleanerEditor::openBand (int band, Point at)
{
    const auto b = proc.band (band); enum { modes = 10, channels = 20, kinds = 30, turn = 40, removes = 41, alone = 42, follows = 50 };
    const bool several = graph.count() > 1;
    std::vector<ListView::Row> rows {
        { "Dynamic", {}, b.mode == dynamic, modes }, { "Spectral", {}, b.mode == spectral, modes + 1 }, {},
        { "Stereo", {}, b.channel == stereo, channels }, { "Mid", {}, b.channel == mid, channels + 1 }, { "Side", {}, b.channel == side, channels + 2 }, {},
        { "Bell", {}, b.kind == bell, kinds }, { "Low shelf", {}, b.kind == lowShelf, kinds + 1 }, { "High shelf", {}, b.kind == highShelf, kinds + 2 }, {},
        { "This track", {}, ! b.sidechain, follows }, { "Sidechain", {}, b.sidechain, follows + 1 }, {},
        { "Solo", {}, proc.solo == band, alone }, { b.on ? "Turn off" : "Turn on", {}, false, turn }, { several ? "Remove bands" : "Remove band", {}, false, removes } };
    list.onPick = [this, b, band] (int id)
    {
        using namespace ParamIDs;
        if (id == alone) { const bool was = proc.solo == band; graph.select (1u << band); proc.solo = was ? -1 : band; return; }
        for (int i = 0; i < bandCount; ++i)
        {
            if (! graph.has (i)) continue;
            if (id == removes) proc.put (i, used, 0); else if (id == turn) proc.put (i, on, b.on ? 0.0f : 1.0f);
            else proc.put (i, id < channels ? mode : id < kinds ? channel : id < turn ? kind : sidechain, (float) (id % 10));
        }
        if (id == removes) graph.select (0);
    };
    const float h = ListView::heightOf (rows, 27); Rect place (at.x + 20, at.y - h / 2, 170, h);
    if (place.getRight() > designWidth - 10) place.setX (at.x - 20 - place.getWidth());
    place.setY (juce::jlimit (12.0f, designHeight - 12 - h, place.getY()));
    list.open (rows, place, 27, Look::bands[band]);
}

void CleanerEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    step (lastTime > 0 ? juce::jlimit (0.0, 0.1, now - lastTime) : 0.0);
    lastTime = now;
}

// The panel opens at the bottom, or at the top when it would cover the band's own dot. It stays put while something is dragged.
void CleanerEditor::placePanel()
{
    if (graph.dragging()) unplaced = true;
    if (seenZoom != moving.zoom) { seenZoom = moving.zoom; unplaced = true; }
    const bool settled = ! (moving.scale != Graph::scale (moving.zoom));
    if (! unplaced || ! settled || graph.dragging()) return;
    unplaced = false; if (graph.only() < 0) return;
    const float y = graph.place ({ graph.only() }).y + (float) graph.getY(); const int low = 550, high = 134;
    panel.setTopLeftPosition (panel.getX(), y > low - 14 && y < low + panel.getHeight() + 14 ? high : low);
}

void CleanerEditor::step (double seconds)
{
    moving.step (proc, seconds, graph.dragging());
    if (back.zoom != moving.zoom || back.scale != moving.scale) { back.zoom = front.zoom = moving.zoom; back.scale = front.scale = moving.scale; back.repaint(); front.repaint(); }
    juce::uint32 there = 0; for (int i = 0; i < bandCount; ++i) if (moving.bands[i].used) there |= 1u << i;
    if ((graph.selected & ~there) != 0) graph.select (graph.selected & there);        // taken away by a preset or the song
    graph.repaint(); panel.refresh(); presetBox.refresh(); placePanel();
    const auto& view = Graph::views[moving.zoom]; const auto span = "+" + juce::String (view.top) + " / " + minus (juce::String (view.bottom)); if (span != zoom.getButtonText()) zoom.setButtonText (span);
    // While a dot is dragged down behind the panel, the panel steps aside.
    const bool inTheWay = graph.dragging() && graph.only() >= 0 && panel.getBounds().toFloat().expanded (24).contains (graph.place ({ graph.only() }) + graph.getPosition().toFloat());
    const float seen = panel.getAlpha(), to = inTheWay ? 0.12f : 1.0f; if (seen != to) panel.setAlpha (std::abs (to - seen) < 0.02f ? to : seen + (to - seen) * 0.25f);

    for (auto* v : { &input, &mix, &output }) { const auto text = v->param.getCurrentValueAsText(); if (text != v->shown) { v->shown = text; v->repaint(); } }
    const bool on = proc.listens; if (listens.getToggleState() != on) { listens.setToggleState (on, juce::dontSendNotification); again.setToggleState (on, juce::dontSendNotification); again.setButtonText (on ? "Listen again" : "Listen"); }
    const bool resting = told || listens.isOver() || again.isOver(); rested = resting ? rested + seconds : 0; if (bubble.isVisible() != (rested > 0.35)) { bubble.setVisible (rested > 0.35); bubble.toFront (false); }
    const float progress = on && proc.listening ? std::min (0.99f, proc.progress.load()) : 1.0f;
    if (progress != again.progress) { again.progress = progress; again.repaint(); }

    juce::String text;
    if (! list.isVisible()) for (auto* c = getComponentAt (getMouseXYRelative()); c != nullptr && c != this; c = c->getParentComponent()) if (auto* e = dynamic_cast<Explained*> (c)) { text = e->about; break; }
    const int one = graph.only();
    if (text.isEmpty() && one >= 0 && moving.bands[one].sidechain && ! proc.hearsSide) text = "Nothing on the sidechain yet. Pick a track in the Side Chain menu of your music program.";
    if (text.isEmpty() && proc.solo >= 0) text = "Solo: you only hear the part this band works on. Click S again for the whole song.";
    if (text.isEmpty())
        text = graph.count() > 1 ? juce::String (graph.count()) + " bands selected. Drag one up or down and they all move."
             : there == (1u << bandCount) - 1 ? juce::String ("All 6 bands in use") : juce::String ("Double-click the line to add a band");
    if (text != hint.text) { hint.text = text; hint.repaint(); }
}
