// Apollo Trinity - over-the-air updates.
// Reads a small manifest from the public "trinity-updates" branch on GitHub (no token, no login),
// downloads the installer, checks its SHA-256 and launches it.
#pragma once
#include "Product.h"
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_cryptography/juce_cryptography.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace apollo
{
class Updater final : private juce::Thread
{
public:
    struct Info
    {
        juce::String version, url, sha256, notes;
        bool required = false;      // the running version is below the manifest's "minimum"
        bool valid() const { return version.isNotEmpty() && url.isNotEmpty(); }
    };

    static constexpr const char* manifestUrl = "https://raw.githubusercontent.com/rchase-sudo/new-plugin/" APOLLO_UPDATE_CHANNEL "/latest.json";

    explicit Updater (juce::String currentVersion) : juce::Thread ("Apollo Updater"), current (std::move (currentVersion)) {}
    ~Updater() override { *alive = false; stopThread (5000); }

    /** Result of the last check in this process (checks run once per process). */
    static Info& cached() { static Info info; return info; }

    std::function<void (const Info&)> onAvailable;                 // message thread
    std::function<void (float)> onProgress;                        // message thread, 0..1
    std::function<void (bool ok, const juce::String& message)> onInstallStarted;

    void check()
    {
        static std::atomic<bool> checked { false };
        if (cached().valid()) { if (onAvailable) onAvailable (cached()); return; }
        if (checked.exchange (true)) return;
        mode = Mode::check; startThread();
    }
    /** Checks the server right now (the "Update" button / periodic check). onChecked reports the result. */
    void checkNow() { if (isThreadRunning()) return; mode = Mode::check; startThread(); }
    std::function<void (bool updateAvailable)> onChecked;           // message thread
    std::atomic<bool> lastCheckFailed { false };                    // the server couldn't be reached
    void install (const Info& info) { if (isThreadRunning()) return; target = info; mode = Mode::download; startThread(); }

    static int compare (const juce::String& a, const juce::String& b)
    {
        auto pa = juce::StringArray::fromTokens (a.retainCharacters ("0123456789."), ".", "");
        auto pb = juce::StringArray::fromTokens (b.retainCharacters ("0123456789."), ".", "");
        for (int i = 0; i < juce::jmax (pa.size(), pb.size()); ++i)
        {
            const int x = pa[i].getIntValue(), y = pb[i].getIntValue();
            if (x != y) return x < y ? -1 : 1;
        }
        return 0;
    }

private:
    enum class Mode { check, download };

    void run() override
    {
        if (mode == Mode::check) runCheck(); else runDownload();
    }

    void runCheck()
    {
        // never use a cached copy: GitHub's CDN and the OS both cache this file for minutes otherwise
        const auto url = juce::String (manifestUrl) + "?t=" + juce::String (juce::Time::currentTimeMillis());
        auto stream = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                             .withExtraHeaders ("Cache-Control: no-cache\r\nPragma: no-cache")
                                                             .withConnectionTimeoutMs (8000).withNumRedirectsToFollow (3));
        auto none = [this] { juce::MessageManager::callAsync ([this, a = alive] { if (*a && onChecked) onChecked (false); }); };
        if (stream == nullptr) { lastCheckFailed = true; none(); return; }
        lastCheckFailed = false;
        const auto json = juce::JSON::parse (stream->readEntireStreamAsString());
        Info info;
        info.version = json.getProperty ("version", {}).toString();
       #if JUCE_MAC
        const auto mac = json.getProperty ("mac", {});          // { url, sha256 } of the macOS installer (.pkg)
        info.url     = mac.getProperty ("url", {}).toString();
        info.sha256  = mac.getProperty ("sha256", {}).toString().toLowerCase();
       #else
        info.url     = json.getProperty ("url", {}).toString();
        info.sha256  = json.getProperty ("sha256", {}).toString().toLowerCase();
       #endif
        info.notes   = json.getProperty ("notes", {}).toString();
        const auto minimum = json.getProperty ("minimum", {}).toString();
        if (! info.valid() || compare (current, info.version) >= 0) { none(); return; }
        info.required = minimum.isNotEmpty() && compare (current, minimum) < 0;
        juce::MessageManager::callAsync ([this, info, a = alive] { cached() = info; if (! *a) return; if (onAvailable) onAvailable (info); if (onChecked) onChecked (true); });
    }

    void runDownload()
    {
        auto fail = [this] (const juce::String& msg) { juce::MessageManager::callAsync ([this, msg, a = alive] { if (! *a) return; if (onInstallStarted) onInstallStarted (false, msg); }); };
       #if JUCE_MAC
        const juce::String ext = ".pkg";
       #else
        const juce::String ext = ".exe";
       #endif
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (APOLLO_INSTALLER_PREFIX + target.version + ext);
        file.deleteFile();
        int status = 0;
        auto stream = juce::URL (target.url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                                    .withConnectionTimeoutMs (15000).withNumRedirectsToFollow (5).withStatusCode (&status));
        if (stream == nullptr || (status != 0 && status != 200)) { fail ("Couldn't reach the update server."); return; }
        {
            juce::FileOutputStream out (file);
            if (! out.openedOk()) { fail ("Couldn't write the installer."); return; }
            const auto total = stream->getTotalLength();
            juce::HeapBlock<char> buf (65536);
            juce::int64 done = 0, lastReport = 0;
            while (! threadShouldExit())
            {
                const int n = stream->read (buf, 65536);
                if (n <= 0) break;
                out.write (buf, (size_t) n); done += n;
                if (total > 0 && done - lastReport > 262144)
                {
                    lastReport = done; const float p = (float) done / (float) total;
                    juce::MessageManager::callAsync ([this, p, a = alive] { if (! *a) return; if (onProgress) onProgress (p); });
                }
            }
            out.flush();
            if (threadShouldExit()) return;
        }
        if (target.sha256.isNotEmpty() && juce::SHA256 (file).toHexString().toLowerCase() != target.sha256)
        {
            file.deleteFile(); fail ("The download was corrupted. Try again."); return;
        }
       #if JUCE_MAC
        // macOS asks for the admin password once, installs the app + AU + VST3, then the app reopens itself
        juce::ChildProcess installer;
        const auto script = "do shell script \"/usr/sbin/installer -pkg " + file.getFullPathName().quoted ('\'') + " -target /\" with administrator privileges";
        bool launched = installer.start (juce::StringArray { "/usr/bin/osascript", "-e", script }, 0) && installer.waitForProcessToFinish (600000)
                        && installer.getExitCode() == 0;
        if (launched && juce::JUCEApplicationBase::isStandaloneApp())
        {
            juce::ChildProcess relaunch;
            relaunch.start (juce::StringArray { "/bin/sh", "-c", "sleep 2; open -n '/Applications/" APOLLO_APP_NAME ".app' >/dev/null 2>&1 &" }, 0);
            juce::MessageManager::callAsync ([] { if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit(); });
        }
        if (! launched) { fail ("The update wasn't installed (password cancelled?)."); return; }
       #else
        const bool launched = file.startAsProcess ("/SILENT /SUPPRESSMSGBOXES /CLOSEAPPLICATIONS /RESTARTAPPLICATIONS /NORESTART");
       #endif
        juce::MessageManager::callAsync ([this, launched, a = alive] { if (! *a) return; if (onInstallStarted) onInstallStarted (launched, launched ? juce::String() : juce::String ("Couldn't start the installer.")); });
    }

    juce::String current; Mode mode = Mode::check; Info target;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
} // namespace apollo
