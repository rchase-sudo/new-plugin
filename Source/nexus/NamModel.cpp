#include "NamModel.h"
#include <filesystem>
#include <vector>
#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NAM/model_config.h"
#include "NAM/linear.h"
#include "NAM/convnet.h"
#include "NAM/lstm.h"
#include "NAM/container.h"
#include "NAM/sequential.h"
#include "NAM/wavenet/model.h"

namespace nexus
{
struct NamModel::Impl
{
    std::unique_ptr<nam::DSP> dsp;
    std::vector<NAM_SAMPLE> in, out;
};

// The engine registers each model type from a static object in that type's own file. Linked from a static library,
// those files are dropped unless something refers to them - so refer to each one here, and register it if needed.
static void ensureModelTypes()
{
    auto& r = nam::ConfigParserRegistry::instance();
    if (! r.has ("Linear"))             r.registerParser ("Linear", nam::linear::create_config);
    if (! r.has ("ConvNet"))            r.registerParser ("ConvNet", nam::convnet::create_config);
    if (! r.has ("LSTM"))               r.registerParser ("LSTM", nam::lstm::create_config);
    if (! r.has ("SlimmableContainer")) r.registerParser ("SlimmableContainer", nam::container::create_config);
    if (! r.has ("Sequential"))         r.registerParser ("Sequential", nam::sequential::create_config);
    if (! r.has ("WaveNet"))            r.registerParser ("WaveNet", nam::wavenet::create_config);
}

NamModel::NamModel() : impl (new Impl()) {}
NamModel::~NamModel() = default;

std::unique_ptr<NamModel> NamModel::load (const std::string& path, double sampleRate, int maxBlock, std::string& error)
{
    try
    {
        ensureModelTypes();
        std::unique_ptr<NamModel> m (new NamModel());
        m->impl->dsp = nam::get_dsp (std::filesystem::u8path (path));
        if (m->impl->dsp == nullptr) { error = "Not a capture this version can read"; return {}; }
        auto& d = *m->impl->dsp;
        if (d.NumInputChannels() != 1 || d.NumOutputChannels() != 1) { error = "Only mono captures are supported"; return {}; }
        const double r = d.GetExpectedSampleRate();
        m->modelRate = r > 0.0 ? r : 48000.0;
        m->hasLoudness = d.HasLoudness();
        if (m->hasLoudness) m->loudness = d.GetLoudness();
        d.ResetAndPrewarm (sampleRate, maxBlock);
        m->impl->in.assign ((size_t) maxBlock, 0.0); m->impl->out.assign ((size_t) maxBlock, 0.0);
        return m;
    }
    catch (const std::exception& e) { error = e.what(); }
    catch (...) { error = "Could not read the capture"; }
    return {};
}

void NamModel::process (float* io, int n) noexcept
{
    auto& in = impl->in; auto& out = impl->out;
    if (n > (int) in.size()) return;
    for (int i = 0; i < n; ++i) in[(size_t) i] = (NAM_SAMPLE) io[i];
    NAM_SAMPLE* ip = in.data(); NAM_SAMPLE* op = out.data();
    impl->dsp->process (&ip, &op, n);
    for (int i = 0; i < n; ++i) io[i] = (float) out[(size_t) i];
}
} // namespace nexus
