// Apollo Nexus - the signal path: two rows of eight slots, in series (A then B) or parallel (A and B side by side).
#pragma once
#include "NexusBlocks.h"

namespace nexus
{
class Chain
{
public:
    static constexpr int rows = 2, cols = 8;
    enum Routing { series = 0, parallel = 1 };

    std::unique_ptr<Block> grid[rows][cols];
    std::atomic<int> routing { series };
    std::atomic<float> rowLevel[rows] { { 1.0f }, { 1.0f } }, rowPan[rows] { { 0.0f }, { 0.0f } };

    Block* at (int r, int c) const { return juce::isPositiveAndBelow (r, rows) && juce::isPositiveAndBelow (c, cols) ? grid[r][c].get() : nullptr; }

    void prepare (double sampleRate, int maxBlockSize)
    {
        fs = sampleRate; maxBlock = maxBlockSize;
        for (auto& row : grid) for (auto& b : row) if (b) b->prepareBlock (fs, maxBlock);
        for (auto& v : buf) v.assign ((size_t) maxBlock, 0.0f);
        for (int r = 0; r < rows; ++r) { lev[r].prepare (fs, 30.0f); lev[r].snap (rowLevel[r].load()); pn[r].prepare (fs, 30.0f); pn[r].snap (rowPan[r].load()); }
        prepared = true;
    }
    bool isPrepared() const noexcept { return prepared; }
    double sampleRate() const noexcept { return fs; }
    int blockSize() const noexcept { return maxBlock; }

    /** In place, stereo. */
    void process (float* L, float* R, int n) noexcept
    {
        if (routing.load (std::memory_order_relaxed) == series)
        {
            for (int r = 0; r < rows; ++r) runRow (r, L, R, n);
            return;
        }
        // parallel: both rows get the input, then mix with level and pan
        float* l2 = buf[0].data(); float* r2 = buf[1].data();
        std::copy (L, L + n, l2); std::copy (R, R + n, r2);
        runRow (0, L, R, n);
        runRow (1, l2, r2, n);
        for (int r = 0; r < rows; ++r) { lev[r].set (rowLevel[r].load()); pn[r].set (rowPan[r].load()); }
        for (int i = 0; i < n; ++i)
        {
            const float a = lev[0].next(), b = lev[1].next(), pa = pn[0].next(), pb = pn[1].next();
            const float al = a * std::min (1.0f, 1.0f - pa), ar = a * std::min (1.0f, 1.0f + pa);
            const float bl = b * std::min (1.0f, 1.0f - pb), br = b * std::min (1.0f, 1.0f + pb);
            L[i] = 0.75f * (L[i] * al + l2[i] * bl);
            R[i] = 0.75f * (R[i] * ar + r2[i] * br);
        }
    }

    int latency() const
    {
        int total[rows] {};
        for (int r = 0; r < rows; ++r) for (auto& b : grid[r]) if (b && b->enabled.load()) total[r] += b->latency();
        return routing.load() == series ? total[0] + total[1] : std::max (total[0], total[1]);
    }

    //==========================================================================
    juce::var toVar() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("routing", routing.load() == parallel ? "parallel" : "series");
        juce::Array<juce::var> rowsArr;
        for (int r = 0; r < rows; ++r)
        {
            juce::Array<juce::var> slots;
            for (int c = 0; c < cols; ++c) slots.add (blockToVar (grid[r][c].get()));
            auto* ro = new juce::DynamicObject();
            ro->setProperty ("slots", slots); ro->setProperty ("level", rowLevel[r].load()); ro->setProperty ("pan", rowPan[r].load());
            rowsArr.add (juce::var (ro));
        }
        o->setProperty ("rows", rowsArr);
        return juce::var (o);
    }

    static juce::var blockToVar (const Block* b)
    {
        if (b == nullptr) return {};
        auto* o = new juce::DynamicObject();
        o->setProperty ("model", b->info.id);
        o->setProperty ("on", b->enabled.load());
        auto* p = new juce::DynamicObject();
        for (int i = 0; i < b->numParams(); ++i) p->setProperty (b->info.params[(size_t) i].id, b->get (i));
        o->setProperty ("params", juce::var (p));
        return juce::var (o);
    }

    static std::unique_ptr<Block> blockFromVar (const juce::var& v)
    {
        if (! v.isObject()) return {};
        auto b = createBlock (v.getProperty ("model", "").toString());
        if (b == nullptr) return {};
        b->enabled.store ((bool) v.getProperty ("on", true));
        if (auto* p = v.getProperty ("params", {}).getDynamicObject())
            for (int i = 0; i < b->numParams(); ++i)
                if (p->hasProperty (b->info.params[(size_t) i].id)) b->set (i, (float) p->getProperty (b->info.params[(size_t) i].id));
        return b;
    }

    static std::unique_ptr<Chain> fromVar (const juce::var& v)
    {
        auto c = std::make_unique<Chain>();
        c->routing.store (v.getProperty ("routing", "series").toString() == "parallel" ? parallel : series);
        if (auto* arr = v.getProperty ("rows", {}).getArray())
            for (int r = 0; r < juce::jmin (rows, arr->size()); ++r)
            {
                const auto& ro = arr->getReference (r);
                c->rowLevel[r].store ((float) ro.getProperty ("level", 1.0f));
                c->rowPan[r].store ((float) ro.getProperty ("pan", 0.0f));
                if (auto* slots = ro.getProperty ("slots", {}).getArray())
                    for (int k = 0; k < juce::jmin (cols, slots->size()); ++k)
                        c->grid[r][k] = blockFromVar (slots->getReference (k));
            }
        return c;
    }

    /** The default starting rig: gate, drive, amp, cab, delay, reverb. */
    static juce::var defaultRig()
    {
        return juce::JSON::parse (R"({"routing":"series","rows":[{"slots":[
            {"model":"gate","on":true,"params":{}},{"model":"green","on":false,"params":{}},{"model":"riot","on":true,"params":{}},
            {"model":"cab","on":true,"params":{}},{"model":"delay","on":false,"params":{}},{"model":"hall","on":true,"params":{"mix":0.16}},null,null]},
            {"slots":[null,null,null,null,null,null,null,null]}]})");
    }

private:
    void runRow (int r, float* L, float* R, int n) noexcept
    {
        for (auto& b : grid[r]) if (b) b->run (L, R, n);
    }
    double fs = 48000.0; int maxBlock = 512; bool prepared = false;
    std::vector<float> buf[2];
    apollo::Smooth lev[rows], pn[rows];
};
} // namespace nexus
