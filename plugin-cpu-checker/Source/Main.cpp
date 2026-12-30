#include "Checker.h"
#include <iostream>

// Opens the app's window, or, when the app starts a second copy of itself, does one job:
//   --measure <job file> <result file>    measures one plug-in
//   --adjust  <job file> <result file>    shows a plug-in so its knobs can be set
// For checks:  --list,  --picture <file> [empty],  --try <part of a name>,  --knobs <job file>
class CheckerApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String&) override
    {
        const auto args = getCommandLineParameterArray(); const auto file = [&] (int i) { return juce::File::getCurrentWorkingDirectory().getChildFile (args[i]); };
        const auto how = args[0]; const auto fail = [this] (int code) { setApplicationReturnValue (code); quit(); };
        if (how == "--measure" && args.size() == 3)
        {
           #if JUCE_MAC
            juce::Process::setDockIconVisible (false);
           #endif
            thread = measure (Job::fromVar (juce::JSON::parse (file (1))), [this, out = file (2)] (Result r) { out.replaceWithText (juce::JSON::toString (r.toVar())); quit(); });
        }
        else if (how == "--adjust" && args.size() == 3)
        {
            plugin = adjust (Job::fromVar (juce::JSON::parse (file (1))), [this, out = file (2)] (juce::String state, juce::String error)
            { auto* o = new juce::DynamicObject(); o->setProperty ("state", state); o->setProperty ("error", error); out.replaceWithText (juce::JSON::toString (juce::var (o))); quit(); });
        }
        else if (how == "--list") { for (auto& p : findInstalled()) std::cout << p.format << " | " << p.maker << " | " << p.name << " | " << p.version << " | " << p.id << std::endl; quit(); }
        else if (how == "--knobs") { std::cout << knobsOf (Job::fromVar (juce::JSON::parse (file (1)))) << std::endl; quit(); }
        else if (how == "--picture") { if (drawExample (file (1), args[2] != "empty")) quit(); else fail (1); }
        else if (how == "--try")
        {
            for (auto& p : findInstalled()) if ((p.maker + " " + p.name).containsIgnoreCase (args[1]))
            {
                Job job; job.plugin = p; if (args[2].isNotEmpty()) job.setup.block = args[2].getIntValue();
                thread = measure (job, [this] (Result r) { std::cout << juce::JSON::toString (r.toVar()) << std::endl; setApplicationReturnValue (r.error.isEmpty() ? 0 : 1); quit(); }); return;
            }
            std::cout << "Not found" << std::endl; fail (1);
        }
        else window = std::make_unique<Main>();
    }
    void shutdown() override { window = nullptr; thread = nullptr; plugin = nullptr; }

private:
    struct Main : juce::DocumentWindow
    {
        Main() : DocumentWindow ("Plugin CPU Checker", juce::Colour (0xff031524), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true); setContentOwned (createChecker().release(), true); setResizable (true, false);
            limits.setFixedAspectRatio ((double) getContentComponent()->getWidth() / getContentComponent()->getHeight()); limits.setSizeLimits (780, 500, 2400, 1700); setConstrainer (&limits);
            const auto screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds; const double k = juce::jmin (1.0, 0.92 * screen.getWidth() / getWidth(), 0.88 * screen.getHeight() / getHeight());
            centreWithSize (juce::roundToInt (getWidth() * k), juce::roundToInt (getHeight() * k)); setVisible (true);
        }
        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
        juce::ComponentBoundsConstrainer limits;
    };
    std::unique_ptr<Main> window; std::unique_ptr<juce::Thread> thread; std::unique_ptr<juce::DocumentWindow> plugin;
};
START_JUCE_APPLICATION (CheckerApp)
