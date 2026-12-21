// Apollo Nexus - loads Neural Amp Modeler (.nam) captures. Wraps the open-source NeuralAmpModelerCore (MIT, Steven Atkinson).
#pragma once
#include <memory>
#include <string>

namespace nexus
{
class NamModel
{
public:
    ~NamModel();
    /** Loads a .nam file (not real-time safe). Returns null and fills error on failure. */
    static std::unique_ptr<NamModel> load (const std::string& path, double sampleRate, int maxBlock, std::string& error);
    /** Mono, in place. n must not exceed the maxBlock given to load(). */
    void process (float* io, int n) noexcept;
    double modelRate = 48000.0;      // the rate the capture was trained at
    bool hasLoudness = false; double loudness = -18.0;
private:
    NamModel();
    struct Impl; std::unique_ptr<Impl> impl;
};
} // namespace nexus
