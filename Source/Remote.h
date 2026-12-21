#pragma once
#include "Product.h"
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include "BinaryData.h"
#include <cerrno>
#if ! JUCE_WINDOWS
 #include <unistd.h>
 #include <sys/socket.h>
#endif

/** Anything the remote can drive (Trinity, Nexus). remoteRequest runs on the message thread. */
struct RemoteHost
{
    virtual ~RemoteHost() = default;
    virtual juce::var remoteRequest (const juce::String& method, const juce::String& path, const juce::var& body, int& status) = 0;
};


/*  Small HTTP server for the iPad remote. Serves the control page (Resources/web/remote.html) and a JSON API.
    Every API call runs on the message thread through ApolloAudioProcessor::remoteRequest, so the remote
    never touches the audio thread or the editor directly. Listens on the first free port from 8320. */
class RemoteServer final : private juce::Thread
{
public:
    explicit RemoteServer (RemoteHost& p) : juce::Thread ("Apollo Remote"), proc (p) {}
    ~RemoteServer() override
    {
        alive->store (false);
        listener.close();
        stopThread (3000);
        pool.removeAllJobs (true, 3000);
    }

    void start()
    {
        for (int prt = 8320; prt < 8330; ++prt)
            if (listener.createListener (prt)) { boundPort = prt; break; }
        if (boundPort > 0) startThread();
    }
    int port() const noexcept { return boundPort; }

    /** Addresses an iPad on the same Wi-Fi can use. */
    static juce::StringArray addresses (int prt)
    {
        juce::StringArray out;
       #if JUCE_WINDOWS
        auto host = juce::SystemStats::getComputerName().replaceCharacter (' ', '-');
       #else
        char hn[256] {}; ::gethostname (hn, sizeof (hn) - 1);    // the real Bonjour name, e.g. Emilys-MacBook-Pro.local
        juce::String host (hn);
       #endif
        if (host.isNotEmpty())
            out.add ("http://" + (host.endsWithIgnoreCase (".local") ? host : host + ".local") + ":" + juce::String (prt));
        // Wi-Fi / hotspot addresses first; virtual adapters (Hyper-V, WSL, Docker, VPNs) usually sit in 172.16-31 and go last
        auto rank = [] (const juce::String& ip)
        {
            if (ip.startsWith ("192.168.")) return 0;
            if (ip.startsWith ("172.20.10.")) return 1;   // iPhone hotspot
            if (ip.startsWith ("10.")) return 2;
            return 3;
        };
        juce::StringArray ips;
        for (auto& a : juce::IPAddress::getAllAddresses (false))
            if (a != juce::IPAddress::local() && ! a.toString().startsWith ("169.254")) ips.add (a.toString());
        std::stable_sort (ips.begin(), ips.end(), [&] (const juce::String& x, const juce::String& y) { return rank (x) < rank (y); });
        juce::StringArray numeric;
        for (auto& ip : ips) numeric.add ("http://" + ip + ":" + juce::String (prt));
       #if JUCE_WINDOWS
        numeric.addArray (out); out = numeric;      // Windows doesn't reliably answer .local names: lead with the number
       #else
        out.addArray (numeric);
       #endif
        return out;
    }

private:
    struct Shared { juce::WaitableEvent done; juce::var result; int status = 200; };

    void run() override
    {
        while (! threadShouldExit())
        {
            std::unique_ptr<juce::StreamingSocket> c (listener.waitForNextConnection());
            if (c == nullptr) { if (threadShouldExit()) break; juce::Thread::sleep (20); continue; }
            auto* raw = c.release();
            pool.addJob ([this, raw, a = alive]
            {
                std::unique_ptr<juce::StreamingSocket> sock (raw);
               #if ! JUCE_WINDOWS
                if (const int sb = juce::SystemStats::getEnvironmentVariable ("APOLLO_TEST_SNDBUF", {}).getIntValue(); sb > 0)   // tests: mimic a small macOS send buffer
                    ::setsockopt (sock->getRawSocketHandle(), SOL_SOCKET, SO_SNDBUF, &sb, sizeof (sb));
               #endif
                if (a->load()) handle (*sock, a);
            });
        }
    }

    static bool readRequest (juce::StreamingSocket& s, juce::String& method, juce::String& path, juce::String& body)
    {
        juce::MemoryBlock buf; char tmp[4096];
        int headerEnd = -1; juce::int64 contentLength = 0;
        auto deadline = juce::Time::getMillisecondCounter() + 1500;   // idle preconnects are dropped quickly
        while (juce::Time::getMillisecondCounter() < deadline)
        {
            if (s.waitUntilReady (true, 200) <= 0) continue;
            const int n = s.read (tmp, sizeof (tmp), false);
            if (n <= 0) return false;
            buf.append (tmp, (size_t) n);
            deadline = juce::Time::getMillisecondCounter() + 3000;
            if (buf.getSize() > 4 * 1024 * 1024) return false;
            const juce::String text (static_cast<const char*> (buf.getData()), buf.getSize());
            if (headerEnd < 0)
            {
                headerEnd = text.indexOf ("\r\n\r\n");
                if (headerEnd < 0) continue;
                juce::StringArray lines; lines.addTokens (text.substring (0, headerEnd), "\r\n", "");
                lines.removeEmptyStrings();
                if (lines.isEmpty()) return false;
                auto first = juce::StringArray::fromTokens (lines[0], " ", "");
                if (first.size() < 2) return false;
                method = first[0]; path = first[1];
                for (auto& l : lines)
                    if (l.startsWithIgnoreCase ("content-length:")) contentLength = l.fromFirstOccurrenceOf (":", false, false).trim().getLargeIntValue();
            }
            const auto have = (juce::int64) buf.getSize() - (headerEnd + 4);
            if (have >= contentLength)
            {
                body = juce::String::fromUTF8 (static_cast<const char*> (buf.getData()) + headerEnd + 4, (int) contentLength);
                return true;
            }
        }
        return false;
    }

    static void send (juce::StreamingSocket& s, int status, const juce::String& type, const void* data, size_t size)
    {
        const juce::String reason = status == 200 ? "OK" : status == 404 ? "Not Found" : status == 400 ? "Bad Request" : "Service Unavailable";
        juce::String head = "HTTP/1.1 " + juce::String (status) + " " + reason + "\r\n"
                            "Content-Type: " + type + "\r\nContent-Length: " + juce::String ((juce::int64) size) + "\r\n"
                            "Cache-Control: no-store\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n";
        juce::MemoryBlock out (head.toRawUTF8(), head.getNumBytesAsUTF8());
        out.append (data, size);
        // JUCE leaves the socket non-blocking after a read, so on a slow link (phone hotspot, busy Wi-Fi)
        // send() fills the buffer and returns EAGAIN: wait until it's writable again instead of giving up.
        size_t sent = 0; int stalls = 0;
        while (sent < out.getSize())
        {
            if (s.waitUntilReady (false, 1000) <= 0) { if (++stalls > 20) break; continue; }
            const int n = s.write (static_cast<const char*> (out.getData()) + sent, (int) juce::jmin ((size_t) 65536, out.getSize() - sent));
            if (n > 0) { sent += (size_t) n; stalls = 0; continue; }
            if (n < 0) { if (++stalls > 2000) break; juce::Thread::sleep (2); continue; }   // would block (errno / WSAEWOULDBLOCK): retry
            break;   // peer closed
        }
    }

    void handle (juce::StreamingSocket& s, std::shared_ptr<std::atomic<bool>> a);

    RemoteHost& proc;
    juce::StreamingSocket listener;
    int boundPort = 0;
    juce::ThreadPool pool { 16 };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};

inline void RemoteServer::handle (juce::StreamingSocket& s, std::shared_ptr<std::atomic<bool>> a)
{
    juce::String method, path, body;
    if (! readRequest (s, method, path, body)) return;
    if (method == "OPTIONS") { send (s, 200, "text/plain", "", 0); return; }

    const auto route = path.upToFirstOccurrenceOf ("?", false, false);
    if (! route.startsWith ("/api/"))
    {
        int size = 0; const char* data = nullptr; juce::String type = "text/html; charset=utf-8";
        if (route == "/" || route == "/index.html") data = BinaryData::getNamedResource (APOLLO_REMOTE_PAGE, size);
        else if (route == "/icon.png") { data = BinaryData::getNamedResource ("knob_png", size); type = "image/png"; }
        else if (route == "/bg.jpg") { data = BinaryData::getNamedResource ("background_jpg", size); type = "image/jpeg"; }
        else if (route == "/title.png") { data = BinaryData::getNamedResource ("title_png", size); type = "image/png"; }
        else if (route.startsWith ("/pedal/")) { data = BinaryData::getNamedResource (("tall_" + route.fromLastOccurrenceOf ("/", false, false) + "_png").toRawUTF8(), size); type = "image/png"; }
        else if (route == "/font/display.ttf") { data = BinaryData::getNamedResource ("CinzelBold_ttf", size); type = "font/ttf"; }
        else if (route == "/font/text.ttf") { data = BinaryData::getNamedResource ("InterMedium_ttf", size); type = "font/ttf"; }
        else if (route == "/font/text-bold.ttf") { data = BinaryData::getNamedResource ("InterSemiBold_ttf", size); type = "font/ttf"; }
        else if (route == "/manifest.json")
        {
            const juce::String m = juce::String (R"({"name":")") + APOLLO_APP_NAME + R"(","short_name":")" + juce::String (APOLLO_APP_NAME).fromFirstOccurrenceOf (" ", false, false) + R"(","display":"standalone","background_color":"#07080c","theme_color":"#07080c","start_url":"/","icons":[{"src":"/icon.png","sizes":"161x158","type":"image/png"}]})";
            send (s, 200, "application/manifest+json", m.toRawUTF8(), m.getNumBytesAsUTF8()); return;
        }
        if (data == nullptr) { send (s, 404, "text/plain", "not found", 9); return; }
        send (s, 200, type, data, (size_t) size); return;
    }

    auto shared = std::make_shared<Shared>();
    const auto parsed = body.isNotEmpty() ? juce::JSON::parse (body) : juce::var();
    auto* p = &proc;
    juce::MessageManager::callAsync ([shared, a, p, method, path, parsed]
    {
        if (a->load()) shared->result = p->remoteRequest (method, path, parsed, shared->status);
        else shared->status = 503;
        shared->done.signal();
    });
    if (! shared->done.wait (2000)) { send (s, 503, "text/plain", "busy", 4); return; }
    const auto json = juce::JSON::toString (shared->result, true);
    send (s, shared->status, "application/json", json.toRawUTF8(), json.getNumBytesAsUTF8());
}

