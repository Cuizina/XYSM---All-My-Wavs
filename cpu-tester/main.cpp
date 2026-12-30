// Measures how much CPU installed reverb Audio Units use, all in the same way.
//
// Each plug-in is loaded without its window and fed the same music-like sound at 48 kHz in blocks of
// 512 samples. The CPU time spent inside its render call, divided by the length of the sound, is its
// share of one core. The plug-ins take turns over several rounds and the middle result counts, so a
// computer that gets busy or changes speed halfway doesn't favor one of them.
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <random>
#include <string>
#include <vector>
#include <sys/resource.h>
#include <sys/sysctl.h>

static constexpr double rate = 48000;
static constexpr UInt32 block = 512;
static std::string report;

static void say (const char* format, ...)
{
    char line[1024]; va_list a; va_start (a, format); vsnprintf (line, sizeof line, format, a); va_end (a);
    report += line; fputs (line, stdout); fflush (stdout);
}

static std::string text (CFStringRef s)
{
    char b[512] = {}; if (s != nullptr) CFStringGetCString (s, b, sizeof b, kCFStringEncodingUTF8); return b;
}
static std::string lower (std::string s) { for (auto& c : s) c = (char) tolower ((unsigned char) c); return s; }
static bool has (const std::string& s, const char* part) { return lower (s).find (part) != std::string::npos; }
static double seconds (clockid_t c) { timespec t; clock_gettime (c, &t); return (double) t.tv_sec + 1e-9 * (double) t.tv_nsec; }
static double median (std::vector<double> v) { std::sort (v.begin(), v.end()); return v.empty() ? 0 : v[v.size() / 2]; }

// Twenty seconds of kick, snare-like noise and chords, different left and right, that loops.
static std::vector<float> song[2];
static void compose()
{
    const size_t n = (size_t) (20 * rate); std::mt19937 dice (1); std::uniform_real_distribution<float> any (-1, 1);
    const double notes[4][3] = { { 220, 261.6, 329.6 }, { 174.6, 220, 261.6 }, { 130.8, 164.8, 196 }, { 196, 246.9, 293.7 } };
    for (int c = 0; c < 2; ++c)
    {
        song[c].resize (n); float dull = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const double t = (double) i / rate, beat = std::fmod (t, 0.5), bar = std::fmod (t + 0.5, 1.0); double v = 0;
            v += 0.4 * std::exp (-beat * 14) * std::sin (2 * M_PI * (50 * beat + 4 * (1 - std::exp (-beat * 30))));
            dull += 0.35f * (any (dice) - dull); v += 0.5 * dull * std::exp (-bar * 18);
            const auto& chord = notes[(int) (t / 2.5) % 4]; const double fade = std::exp (-std::fmod (t, 2.5) * 1.2);
            for (int k = 0; k < 3; ++k) for (int h = 1; h < 6; ++h) v += 0.05 * fade / h * std::sin (2 * M_PI * chord[k] * h * t + c * k);
            song[c][i] = (float) v;
        }
    }
}

struct Plugin
{
    AudioUnit unit = nullptr; UInt32 fault = 0; double at = 0; size_t place = 0; bool silent = false;
    std::vector<float> out[2] { std::vector<float> (block), std::vector<float> (block) };
    struct Param { AudioUnitParameterID id; std::string name; float lo, hi; };
    std::vector<Param> params;

    static OSStatus feed (void* self, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32, UInt32 n, AudioBufferList* io)
    {
        auto& p = *(Plugin*) self;
        for (UInt32 c = 0; c < io->mNumberBuffers; ++c)
        {
            auto* d = (float*) io->mBuffers[c].mData; const auto& s = song[c & 1];
            if (p.silent) memset (d, 0, n * sizeof (float)); else for (UInt32 i = 0; i < n; ++i) d[i] = s[(p.place + i) % s.size()];
        }
        p.place += n; return noErr;
    }

    bool open (AudioComponent which)
    {
        if (AudioComponentInstanceNew (which, &unit) != noErr) { unit = nullptr; return false; }
        AudioStreamBasicDescription f {}; f.mSampleRate = rate; f.mFormatID = kAudioFormatLinearPCM;
        f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved;
        f.mBytesPerPacket = f.mBytesPerFrame = 4; f.mFramesPerPacket = 1; f.mChannelsPerFrame = 2; f.mBitsPerChannel = 32;
        const UInt32 most = block; AURenderCallbackStruct call { feed, this };
        if (AudioUnitSetProperty (unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f) != noErr
         || AudioUnitSetProperty (unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f) != noErr) return false;
        AudioUnitSetProperty (unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &most, sizeof most);
        if (AudioUnitSetProperty (unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &call, sizeof call) != noErr) return false;
        if (AudioUnitInitialize (unit) != noErr) return false;
        UInt32 size = 0; AudioUnitGetPropertyInfo (unit, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &size, nullptr);
        std::vector<AudioUnitParameterID> ids (size / sizeof (AudioUnitParameterID));
        if (! ids.empty()) AudioUnitGetProperty (unit, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &size);
        for (auto id : ids)
        {
            AudioUnitParameterInfo info {}; UInt32 s = sizeof info;
            if (AudioUnitGetProperty (unit, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &s) != noErr) continue;
            const bool cf = (info.flags & kAudioUnitParameterFlag_HasCFNameString) != 0;
            params.push_back ({ id, cf ? text (info.cfNameString) : std::string (info.name), info.minValue, info.maxValue });
        }
        settle(); return true;
    }
    ~Plugin() { if (unit != nullptr) { AudioUnitUninitialize (unit); AudioComponentInstanceDispose (unit); } }

    void settle() { CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.05, false); }    // lets a plug-in finish what it does outside of the sound
    bool set (const std::string& name, double share)
    {
        for (auto& p : params) if (p.name == name) return AudioUnitSetParameter (unit, p.id, kAudioUnitScope_Global, 0, p.lo + (float) share * (p.hi - p.lo), 0) == noErr;
        return false;
    }
    std::string label (const Param& p, float v) const
    {
        AudioUnitParameterStringFromValue q { p.id, &v, nullptr }; UInt32 s = sizeof q;
        if (AudioUnitGetProperty (unit, kAudioUnitProperty_ParameterStringFromValue, kAudioUnitScope_Global, 0, &q, &s) != noErr || q.outString == nullptr) return {};
        const auto t = text (q.outString); CFRelease (q.outString); return t;
    }

    // Renders this much sound. Returns the loudness of its last tenth of a second.
    double run (double length)
    {
        const int blocks = (int) std::ceil (length * rate / block), last = (int) (0.1 * rate / block); double sum = 0;
        struct { AudioBufferList l; AudioBuffer more; } b;
        for (int i = 0; i < blocks; ++i)
        {
            b.l.mNumberBuffers = 2; for (int c = 0; c < 2; ++c) b.l.mBuffers[c] = { 1, block * 4, out[c].data() };
            AudioTimeStamp t {}; t.mFlags = kAudioTimeStampSampleTimeValid; t.mSampleTime = at; at += block; AudioUnitRenderActionFlags flags = 0;
            if (AudioUnitRender (unit, &flags, &t, 0, block, &b.l) != noErr) ++fault;
            if (i >= blocks - last) for (int c = 0; c < 2; ++c) { const auto* d = (const float*) b.l.mBuffers[c].mData; for (UInt32 k = 0; k < block; ++k) sum += (double) d[k] * d[k]; }
        }
        return std::sqrt (sum / std::max (1, last * 2 * (int) block));
    }
    double extra = 0;          // CPU used outside the render call's own thread, in percent
    double percent (double length)
    {
        run (1); const double all = seconds (CLOCK_PROCESS_CPUTIME_ID), mine = seconds (CLOCK_THREAD_CPUTIME_ID);
        run (length); const double m = seconds (CLOCK_THREAD_CPUTIME_ID) - mine, a = seconds (CLOCK_PROCESS_CPUTIME_ID) - all;
        extra = 100 * (a - m) / length; return 100 * m / length;
    }
};

struct Found { AudioComponent part; std::string name; UInt32 version; };
static Found find (const char* a, const char* b)
{
    AudioComponentDescription any {}; Found best { nullptr, {}, 0 };
    for (AudioComponent c = nullptr; (c = AudioComponentFindNext (c, &any)) != nullptr;)
    {
        AudioComponentDescription d {}; AudioComponentGetDescription (c, &d);
        if (d.componentType != kAudioUnitType_Effect && d.componentType != kAudioUnitType_MusicEffect) continue;
        CFStringRef s = nullptr; AudioComponentCopyName (c, &s); const auto name = text (s); if (s != nullptr) CFRelease (s);
        UInt32 v = 0; AudioComponentGetVersion (c, &v);
        if (has (name, a) && has (name, b) && (best.part == nullptr || v > best.version)) best = { c, name, v };
    }
    return best;
}

struct Case { std::string title; Found what; std::vector<std::pair<std::string, double>> knobs; std::vector<double> results {}; double extra = 0; };

int main (int count, char** args)
{
    setvbuf (stdout, nullptr, _IOLBF, 0);
    const bool quick = count > 1 && ! strcmp (args[1], "quick"); const int rounds = quick ? 3 : 7; const double length = quick ? 5 : 20;
    compose();
    char cpu[256] = "?"; size_t s = sizeof cpu; sysctlbyname ("machdep.cpu.brand_string", cpu, &s, nullptr, 0);
    say ("REVERB CPU TEST\n%s\n48 kHz, blocks of 512, windows closed. Percent of one core.\n\n", cpu);

    const Found ours = find ("sh'reverb", "all my wavs"), vintage = find ("vintage", "valhalla"), shimmer = find ("shimmer", "valhalla");
    const auto listed = [] (const char* called, const Found& f) { if (f.part) say ("%s: found, version %u.%u.%u\n", called, f.version >> 16, (f.version >> 8) & 255, f.version & 255); else say ("%s: NOT FOUND\n", called); };
    listed ("Sh'Reverb", ours); listed ("VintageVerb", vintage); listed ("Shimmer", shimmer); say ("\n");

    const auto rooms = [] (int which) { return std::vector<std::pair<std::string, double>> { { "Shadow On", which & 1 ? 1 : 0 }, { "Shade On", which & 2 ? 1 : 0 }, { "Sheen On", which & 4 ? 1 : 0 } }; };
    const auto turned = [&] (int which, std::vector<std::string> names) { auto k = rooms (which); for (auto& n : names) for (auto what : { "Color", "Duck", "Move", "Presence", "Width" }) k.push_back ({ n + " " + what, 0.6 }); return k; };
    std::vector<Case> cases;
    if (ours.part)
    {
        cases.push_back ({ "Sh'Reverb, Shadow alone", ours, rooms (1) });
        cases.push_back ({ "Sh'Reverb, Shade alone", ours, rooms (2) });
        cases.push_back ({ "Sh'Reverb, Shade, knobs up", ours, turned (2, { "Shade" }) });
        cases.push_back ({ "Sh'Reverb, Sheen alone", ours, rooms (4) });
        cases.push_back ({ "Sh'Reverb, Sheen, knobs up", ours, turned (4, { "Sheen" }) });
        cases.push_back ({ "Sh'Reverb, all three on", ours, rooms (7) });
        cases.push_back ({ "Sh'Reverb, all three off", ours, rooms (0) });
    }
    if (vintage.part) cases.push_back ({ "VintageVerb, as it opens", vintage, {} });
    if (shimmer.part) cases.push_back ({ "Shimmer, as it opens", shimmer, {} });
    if (quick) { const Found apple = find ("matrixreverb", "apple"); if (apple.part) cases.push_back ({ "Apple reverb", apple, {} }); }

    std::string notes;
    for (int r = 0; r < rounds; ++r)
    {
        printf ("Round %d of %d...\n", r + 1, rounds);
        for (auto& c : cases)
        {
            Plugin p; if (! p.open (c.what.part)) { if (r == 0) notes += c.title + ": did not open\n"; continue; }
            for (auto& [name, share] : c.knobs) if (! p.set (name, share) && r == 0) notes += c.title + ": no knob called " + name + "\n";
            p.settle(); c.results.push_back (p.percent (length)); c.extra = std::max (c.extra, p.extra);
            if (r == 0)
            {
                const double loud = p.run (1); p.silent = true; p.run (0.4); const double tail = p.run (0.15);
                char line[256]; snprintf (line, sizeof line, "%s: tail %.0f dB\n", c.title.c_str(), 20 * std::log10 (std::max (1e-9, tail) / std::max (1e-9, loud))); notes += line;
            }
            if (p.fault) notes += c.title + ": render errors\n";
        }
    }
    say ("\n");
    for (auto& c : cases) if (! c.results.empty())
    {
        const auto [lo, hi] = std::minmax_element (c.results.begin(), c.results.end());
        say ("%-28s %6.2f%%   (%.2f to %.2f)%s\n", c.title.c_str(), median (c.results), *lo, *hi, c.extra > 0.1 ? "  + helper threads" : "");
        if (c.extra > 0.1) say ("%-28s %6.2f%%\n", "   helper threads, at most", c.extra);
    }

    // Valhalla's modes are different reverbs inside, so each one is measured.
    for (const auto& f : { vintage, shimmer, quick ? ours : Found { nullptr, {}, 0 } })
    {
        if (f.part == nullptr) continue;
        Plugin p; if (! p.open (f.part)) continue;
        std::vector<const Plugin::Param*> modes; for (auto& q : p.params) if (has (q.name, "mode") && modes.size() < 2) modes.push_back (&q);
        say ("\n%s\n", f.name.c_str());
        if (modes.empty()) { say ("no Mode setting; it has:"); for (auto& q : p.params) say (" %s;", q.name.c_str()); say ("\n"); continue; }
        const auto stops = [&] (const Plugin::Param& q)
        {
            std::vector<std::pair<std::string, float>> v;
            for (int i = 0; i <= 400; ++i) { const float x = q.lo + (q.hi - q.lo) * (float) i / 400; const auto l = p.label (q, x); if (v.empty() || v.back().first != l) v.push_back ({ l, x }); }
            if (v.size() < 2 || v.size() > 40) { v.clear(); for (int i = 0; i < 24; ++i) v.push_back ({ std::to_string (i + 1), q.lo + (q.hi - q.lo) * (float) i / 23 }); }
            else for (auto& [l, x] : v) x = std::min (q.hi, x + (q.hi - q.lo) / 800);
            return v;
        };
        std::vector<double> all; const auto first = stops (*modes[0]); const auto second = modes.size() > 1 ? stops (*modes[1]) : std::vector<std::pair<std::string, float>> { { "", 0 } };
        for (auto& [l1, x1] : first)
        {
            AudioUnitSetParameter (p.unit, modes[0]->id, kAudioUnitScope_Global, 0, x1, 0); say ("  %-24s", l1.c_str());
            for (auto& [l2, x2] : second)
            {
                if (modes.size() > 1) AudioUnitSetParameter (p.unit, modes[1]->id, kAudioUnitScope_Global, 0, x2, 0);
                p.settle(); std::vector<double> v; for (int i = 0; i < 3; ++i) v.push_back (p.percent (3)); all.push_back (median (v)); say (" %5.2f%%", all.back());
            }
            say ("\n");
        }
        say ("  lowest %.2f%%, middle %.2f%%, highest %.2f%%\n", *std::min_element (all.begin(), all.end()), median (all), *std::max_element (all.begin(), all.end()));
    }
    if (! notes.empty()) say ("\nChecks\n%s", notes.c_str());

    if (FILE* copy = popen ("/usr/bin/pbcopy", "w")) { fputs (report.c_str(), copy); pclose (copy); printf ("\nDONE. The results are copied. Paste them into the chat with Command + V.\n"); }
    return 0;
}
