// Apollo Nexus - the signal path: four rows of eight slots. Series (A > B > C > D), parallel (every row side by side),
// or dual (A > B alongside C > D, like two separate rigs blended).
#pragma once
#include "NexusBlocks.h"

namespace nexus
{
class Chain
{
public:
    static constexpr int rows = 4, cols = 8;
    enum Routing { series = 0, parallel = 1, dual = 2 };
    static const char* routingName (int r) { return r == parallel ? "parallel" : r == dual ? "dual" : "series"; }
    static int routingFromName (const juce::String& n) { return n == "parallel" ? parallel : n == "dual" ? dual : series; }
    /** Parallel paths ("lanes") for a routing: which rows run in series inside each lane. */
    static int numLanes (int routing) { return routing == parallel ? rows : routing == dual ? 2 : 1; }
    bool rowUsed (int r) const { for (auto& b : grid[r]) if (b) return true; return false; }
    bool laneUsed (int routing, int lane) const { return routing == parallel ? rowUsed (lane) : routing == dual ? (rowUsed (lane * 2) || rowUsed (lane * 2 + 1)) : true; }

    std::unique_ptr<Block> grid[rows][cols];
    std::atomic<int> routing { series };
    std::atomic<float> rowLevel[rows] { { 1.0f }, { 1.0f }, { 1.0f }, { 1.0f } }, rowPan[rows] { { 0.0f }, { 0.0f }, { 0.0f }, { 0.0f } };
    std::atomic<float> tempo { 120.0f };
    int scene = 0;                                   // current scene (message thread)
    juce::StringArray sceneNames;

    void adopt (Block* b) { if (b != nullptr) b->tempo = &tempo; }
    /** Stores the current state into the scene you are leaving and recalls the new one. */
    void setScene (int s)
    {
        s = juce::jlimit (0, Block::numScenes - 1, s);
        if (s == scene) return;
        for (auto& row : grid) for (auto& b : row) if (b) { b->storeScene (scene); b->recallScene (s); }
        scene = s;
    }
    juce::String sceneName (int s) const { return s < sceneNames.size() && sceneNames[s].isNotEmpty() ? sceneNames[s] : "Scene " + juce::String::charToString ((juce::juce_wchar) ('A' + s)); }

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
        const int mode = routing.load (std::memory_order_relaxed);
        if (mode == series) { for (int r = 0; r < rows; ++r) runRow (r, L, R, n); return; }
        // lanes side by side: each gets the input, then they are mixed with level and pan (taken from the lane's first row)
        const int lanes = numLanes (mode), step = mode == dual ? 2 : 1;
        int active = 0; for (int k = 0; k < lanes; ++k) if (laneUsed (mode, k)) ++active;
        if (active == 0) return;
        float* inL = buf[0].data(); float* inR = buf[1].data(); float* tL = buf[2].data(); float* tR = buf[3].data();
        std::copy (L, L + n, inL); std::copy (R, R + n, inR);
        std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f);
        const float norm = active == 1 ? 1.0f : 1.5f / (float) active;
        for (int k = 0; k < lanes; ++k)
        {
            const int r0 = k * step;
            lev[r0].set (rowLevel[r0].load()); pn[r0].set (rowPan[r0].load());
            if (! laneUsed (mode, k)) { lev[r0].snap (lev[r0].target); pn[r0].snap (pn[r0].target); continue; }
            std::copy (inL, inL + n, tL); std::copy (inR, inR + n, tR);
            for (int r = r0; r < r0 + step; ++r) runRow (r, tL, tR, n);
            for (int i = 0; i < n; ++i)
            {
                const float a = lev[r0].next() * norm, pa = pn[r0].next();
                L[i] += tL[i] * a * std::min (1.0f, 1.0f - pa);
                R[i] += tR[i] * a * std::min (1.0f, 1.0f + pa);
            }
        }
    }

    int latency() const
    {
        int total[rows] {};
        for (int r = 0; r < rows; ++r) for (auto& b : grid[r]) if (b && b->enabled.load()) total[r] += b->latency();
        const int mode = routing.load();
        if (mode == series) return total[0] + total[1] + total[2] + total[3];
        if (mode == dual) return std::max (total[0] + total[1], total[2] + total[3]);
        return std::max (std::max (total[0], total[1]), std::max (total[2], total[3]));
    }

    //==========================================================================
    juce::var toVar() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("routing", routingName (routing.load()));
        o->setProperty ("tempo", tempo.load()); o->setProperty ("scene", scene);
        { juce::Array<juce::var> names; for (int s = 0; s < Block::numScenes; ++s) names.add (s < sceneNames.size() ? sceneNames[s] : juce::String()); o->setProperty ("sceneNames", names); }
        juce::Array<juce::var> rowsArr;
        for (int r = 0; r < rows; ++r)
        {
            juce::Array<juce::var> slots;
            for (int c = 0; c < cols; ++c) slots.add (blockToVar (grid[r][c].get(), scene));
            auto* ro = new juce::DynamicObject();
            ro->setProperty ("slots", slots); ro->setProperty ("level", rowLevel[r].load()); ro->setProperty ("pan", rowPan[r].load());
            rowsArr.add (juce::var (ro));
        }
        o->setProperty ("rows", rowsArr);
        return juce::var (o);
    }

    static juce::var blockToVar (const Block* b, int currentScene = -1)
    {
        if (b == nullptr) return {};
        auto* o = new juce::DynamicObject();
        o->setProperty ("model", b->info.id);
        o->setProperty ("on", b->enabled.load());
        auto* p = new juce::DynamicObject();
        for (int i = 0; i < b->numParams(); ++i) p->setProperty (b->info.params[(size_t) i].id, b->get (i));
        o->setProperty ("params", juce::var (p));
        if (b->userFile.isNotEmpty()) o->setProperty ("file", b->userFile);
        // MIDI assignments
        {
            auto* cc = new juce::DynamicObject(); bool any = false;
            if (b->bypassCC.load() >= 0) { cc->setProperty ("bypass", b->bypassCC.load()); any = true; }
            for (int i = 0; i < b->numParams(); ++i) if (b->paramCC[(size_t) i].load() >= 0) { cc->setProperty (b->info.params[(size_t) i].id, b->paramCC[(size_t) i].load()); any = true; }
            if (any) o->setProperty ("cc", juce::var (cc));
        }
        // scenes (the current scene is written from the live values)
        bool anyScene = false; for (int s = 0; s < Block::numScenes; ++s) anyScene = anyScene || (b->scene[s].used && s != currentScene);
        if (anyScene)
        {
            juce::Array<juce::var> sc;
            for (int s = 0; s < Block::numScenes; ++s)
            {
                const bool cur = s == currentScene;
                if (! cur && ! b->scene[s].used) { sc.add ({}); continue; }
                auto* so = new juce::DynamicObject(); juce::Array<juce::var> vals;
                so->setProperty ("on", cur ? b->enabled.load() : b->scene[s].on);
                for (int i = 0; i < b->numParams(); ++i) vals.add (cur ? b->get (i) : (i < (int) b->scene[s].v.size() ? b->scene[s].v[(size_t) i] : b->get (i)));
                so->setProperty ("v", vals);
                sc.add (juce::var (so));
            }
            o->setProperty ("scenes", sc);
        }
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
        b->userFile = v.getProperty ("file", "").toString();
        if (auto* cc = v.getProperty ("cc", {}).getDynamicObject())
        {
            b->bypassCC.store ((int) cc->getProperties().getWithDefault ("bypass", -1));
            for (int i = 0; i < b->numParams(); ++i) b->paramCC[(size_t) i].store ((int) cc->getProperties().getWithDefault (b->info.params[(size_t) i].id, -1));
        }
        if (auto* sc = v.getProperty ("scenes", {}).getArray())
            for (int s = 0; s < juce::jmin (Block::numScenes, sc->size()); ++s)
            {
                const auto& so = sc->getReference (s); if (! so.isObject()) continue;
                auto& d = b->scene[s]; d.used = true; d.on = (bool) so.getProperty ("on", true);
                d.v.resize ((size_t) b->numParams());
                for (int i = 0; i < b->numParams(); ++i) d.v[(size_t) i] = b->get (i);
                if (auto* vals = so.getProperty ("v", {}).getArray()) for (int i = 0; i < juce::jmin (b->numParams(), vals->size()); ++i) d.v[(size_t) i] = (float) vals->getReference (i);
            }
        return b;
    }

    static std::unique_ptr<Chain> fromVar (const juce::var& v)
    {
        auto c = std::make_unique<Chain>();
        c->routing.store (routingFromName (v.getProperty ("routing", "series").toString()));
        c->tempo.store (juce::jlimit (30.0f, 300.0f, (float) v.getProperty ("tempo", 120.0f)));
        c->scene = juce::jlimit (0, Block::numScenes - 1, (int) v.getProperty ("scene", 0));
        if (auto* names = v.getProperty ("sceneNames", {}).getArray()) for (auto& nm : *names) c->sceneNames.add (nm.toString());
        if (auto* arr = v.getProperty ("rows", {}).getArray())
            for (int r = 0; r < juce::jmin (rows, arr->size()); ++r)
            {
                const auto& ro = arr->getReference (r);
                c->rowLevel[r].store ((float) ro.getProperty ("level", 1.0f));
                c->rowPan[r].store ((float) ro.getProperty ("pan", 0.0f));
                if (auto* slots = ro.getProperty ("slots", {}).getArray())
                    for (int k = 0; k < juce::jmin (cols, slots->size()); ++k)
                        { c->grid[r][k] = blockFromVar (slots->getReference (k)); c->adopt (c->grid[r][k].get()); }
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
    std::vector<float> buf[4];
    apollo::Smooth lev[rows], pn[rows];
};
} // namespace nexus
