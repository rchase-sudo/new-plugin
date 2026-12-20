#pragma once
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include "BinaryData.h"

class ApolloAudioProcessor;

/*  Small HTTP server for the iPad remote. Serves the control page (Resources/web/remote.html) and a JSON API.
    Every API call runs on the message thread through ApolloAudioProcessor::remoteRequest, so the remote
    never touches the audio thread or the editor directly. Listens on the first free port from 8320. */
class RemoteServer final : private juce::Thread
{
public:
    explicit RemoteServer (ApolloAudioProcessor& p) : juce::Thread ("Apollo Remote"), proc (p) {}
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
        auto host = juce::SystemStats::getComputerName().replaceCharacter (' ', '-');
        if (host.isNotEmpty())
            out.add ("http://" + (host.endsWithIgnoreCase (".local") ? host : host + ".local") + ":" + juce::String (prt));
        for (auto& a : juce::IPAddress::getAllAddresses (false))
            if (a != juce::IPAddress::local() && ! a.toString().startsWith ("169.254"))
                out.add ("http://" + a.toString() + ":" + juce::String (prt));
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
        size_t sent = 0;
        while (sent < out.getSize())
        {
            const int n = s.write (static_cast<const char*> (out.getData()) + sent, (int) (out.getSize() - sent));
            if (n <= 0) break;
            sent += (size_t) n;
        }
    }

    void handle (juce::StreamingSocket& s, std::shared_ptr<std::atomic<bool>> a);

    ApolloAudioProcessor& proc;
    juce::StreamingSocket listener;
    int boundPort = 0;
    juce::ThreadPool pool { 16 };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};
