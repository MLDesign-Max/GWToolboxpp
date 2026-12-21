#include "stdafx.h"

#include <atomic>
#include <unordered_map>

#include <GWCA/Context/MapContext.h>
#include <GWCA/GameContainers/GamePos.h>
#include <GWCA/GameEntities/Camera.h>
#include <GWCA/Managers/CameraMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/RenderMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <Defines.h>
#include <Timer.h>
#include <Utils/GameWorldCompositor.h>
#include <Utils/TerrainDrape.h>
#include <Widgets/Minimap/GameWorldRenderer.h>
#include <Widgets/Minimap/Minimap.h>
#include <Windows/Pathfinding/NavMesh.h>           // per-sample plane resolution for path/overlay draping
#include <Windows/Pathfinding/PathfindingWindow.h> // GetResidentNavMesh
#include <ImGuiAddons.h>

#include "GWCA/GameEntities/Agent.h"
#include "GWCA/Managers/AgentMgr.h"

namespace {
    unsigned lerp_steps_per_line = 10;
    float render_max_distance = 5000.f;
    float fog_factor = 0.5f;
    bool need_sync_markers = true;
    bool render_under_ui = true;
    // Stencil the round compass out of overlays so they don't bleed across the minimap.
    bool exclude_compass = true;

    // Test overlays against the scene depth buffer so world geometry hides them.
    bool occlude_behind_terrain = false;

    float z_lift = 2.f; // raise above the surface so lines draw on top of terrain instead of z-fighting it (GW up is -z)

    GameWorldRenderer::RenderableVectors renderables;
    std::mutex renderables_mutex{};

    // Hash index over `renderables`, rebuilt per sync, so the Sync* passes reuse already-draped polys in O(1) instead of O(N^2) matching (which froze the compositor draw on the navmesh overlay's thousands of edges).
    std::unordered_multimap<uint64_t, size_t> renderable_index;

    uint64_t PolyMatchKey(const GameWorldRenderer::GenericPolyRenderable& p)
    {
        uint64_t h = 1469598103934665603ull; // FNV-1a over the fields find_matching_poly compares
        const auto mix = [&h](uint32_t v) { h = (h ^ v) * 1099511628211ull; };
        mix(static_cast<uint32_t>(p.map_id));
        mix(p.col);
        mix(p.filled ? 1u : 0u);
        mix(static_cast<uint32_t>(p.points.size()));
        for (const auto& pt : p.points) {
            mix(*reinterpret_cast<const uint32_t*>(&pt.x));
            mix(*reinterpret_cast<const uint32_t*>(&pt.y));
            mix(pt.zplane);
        }
        return h;
    }

    // Token for our under-UI draw registered with the shared compositor (0 = not registered).
    int compositor_token = 0;

    // Screen-space circle of GW's compass terrain (inside the frame), or false when hidden. Mirrors Minimap's RepositionMinimapToCompass: inset by compass_padding, square off, inscribe.
    bool GetCompassTerrainCircle(float& cx, float& cy, float& radius)
    {
        const auto* frame = GW::UI::GetFrameByLabel(L"Compass");
        if (!frame || !frame->IsCreated() || !frame->IsVisible()) {
            return false;
        }
        constexpr float compass_padding = 1.05f;
        auto top_left = frame->position.GetTopLeftOnScreen(frame);
        auto bottom_right = frame->position.GetBottomRightOnScreen(frame);
        const float height = bottom_right.y - top_left.y;
        if (height <= 0.f) {
            return false;
        }
        const float diff = height - height / compass_padding;
        top_left.y += diff;
        top_left.x += diff;
        bottom_right.x -= diff;
        bottom_right.y = top_left.y + (bottom_right.x - top_left.x);
        cx = 0.5f * (top_left.x + bottom_right.x);
        cy = 0.5f * (top_left.y + bottom_right.y);
        radius = 0.5f * (bottom_right.x - top_left.x);
        return radius > 0.f;
    }

    // Set/clear `bit` in a screen-space disc over the compass terrain (fixed-function) so the overlay can be punched out to the circular minimap; touches only `bit` to spare GW's stencil, leaves pipeline unset for the caller to restore.
    void MarkCompassStencil(IDirect3DDevice9* device, const float cx, const float cy, const float radius, const DWORD bit, const bool set)
    {
        struct ScreenVertex { float x, y, z, rhw; };
        constexpr unsigned segments = 64;
        ScreenVertex fan[segments + 2];
        fan[0] = {cx, cy, 0.f, 1.f};
        for (unsigned i = 0; i <= segments; i++) {
            const float a = static_cast<float>(i) / static_cast<float>(segments) * DirectX::XM_2PI;
            fan[i + 1] = {cx + radius * std::cos(a), cy + radius * std::sin(a), 0.f, 1.f};
        }

        device->SetVertexShader(nullptr);
        device->SetPixelShader(nullptr);
        device->SetFVF(D3DFVF_XYZRHW);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
        device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
        device->SetRenderState(D3DRS_STENCILENABLE, TRUE);
        device->SetRenderState(D3DRS_STENCILMASK, 0xffffffff);
        device->SetRenderState(D3DRS_STENCILWRITEMASK, bit);
        device->SetRenderState(D3DRS_STENCILREF, set ? bit : 0);
        device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
        device->SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_REPLACE);
        device->SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_REPLACE);
        device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
        device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, segments, fan, sizeof(ScreenVertex));
    }

    constexpr GW::Vec2f lerp(const GW::Vec2f& a, const GW::Vec2f& b, const float t)
    {
        return a * t + b * (1.f - t);
    }

    constexpr auto ALTITUDE_UNKNOWN = TerrainDrape::kNoAltitude;

    // ===== Batched navmesh-overlay line buffer =====
    // One line-list buffer for the navmesh overlay's tens of thousands of edges (per-line CustomLines were O(N^2) per map-load and re-draped on every move): drape it incrementally on the game thread, draw in a single call, render-thread only (no mutex).
    struct NavmeshBatch {
        GW::Constants::MapID map_id = GW::Constants::MapID::None;     // map the LIVE verts belong to
        GW::Constants::MapID pending_map = GW::Constants::MapID::None; // map `lines`/`staging` are being built for
        std::vector<GameWorldRenderer::BatchedLine> lines; // source segments (game coords + colour) being draped
        std::vector<D3DVertex> verts;                      // LIVE draped line-list vertices (drawn)
        std::vector<D3DVertex> staging;                    // next set, draped incrementally; swapped in when done
        size_t build_cursor = 0;                           // next source line to drape into staging
        bool building = false;                             // a staging build is in progress
        IDirect3DVertexBuffer9* vb = nullptr;
        size_t vb_cap = 0;                                 // capacity in vertices
        bool vb_dirty = false;                             // verts changed since last upload
    };
    NavmeshBatch navmesh_batch;
    float navmesh_sample_spacing = 5.f; // gw between surface samples when draping overlay edges (user-tunable)
    // Hard ceiling on draped vertices: a long edge at the minimum 1.f spacing can demand far more samples than the
    // process has memory for. Stop growing before that happens rather than let the allocator fail mid-build.
    constexpr size_t kMaxNavmeshBatchVerts = 4'000'000;
    bool navmesh_batch_capped_warned = false;

    // Full mesh (not draped) for the 2D top-down M-key world map. WorldMapWidget redraws these flat each frame.
    std::vector<GameWorldRenderer::BatchedLine> navmesh_worldmap_lines;
    GW::Constants::MapID navmesh_worldmap_map = GW::Constants::MapID::None;

    // Drape a per-frame, wall-clock-bounded slice into `staging`; LIVE `verts` keep drawing until complete, then swap (double-buffer) so a rebuild never blanks the overlay.
    void StepNavmeshBatchBuild()
    {
        auto& b = navmesh_batch;
        if (!b.building) return;
        const GW::PathingMapArray* pm = GW::Map::GetPathingMap();
        const uint32_t num_planes = pm ? static_cast<uint32_t>(pm->size()) : 0;
        if (!num_planes) return; // pathing map not ready yet; retry next frame
        if (b.staging.size() >= kMaxNavmeshBatchVerts) {
            if (!navmesh_batch_capped_warned) {
                navmesh_batch_capped_warned = true;
                Log::Error("GameWorldRenderer: navmesh overlay hit the %zu-vertex cap; raise the sample spacing to see the rest of the mesh.", kMaxNavmeshBatchVerts);
            }
            b.build_cursor = b.lines.size(); // treat as complete so the partial batch still swaps in and draws
        }
        const auto budget_timer = TIMER_INIT();
        const float spacing = std::max(1.f, navmesh_sample_spacing); // user-tunable: smaller = closer to the floor, more verts
        for (; b.build_cursor < b.lines.size(); ++b.build_cursor) {
            if (TIMER_DIFF(budget_timer) >= 2) break; // budget spent; resume next frame
            if (b.staging.size() >= kMaxNavmeshBatchVerts) break; // cap hit mid-line; picked up by the check above next call
            const auto& ln = b.lines[b.build_cursor];
            const float dx = ln.b.x - ln.a.x, dy = ln.b.y - ln.a.y;
            const int steps = std::min(1'000'000, std::max(1, static_cast<int>(std::sqrt(dx * dx + dy * dy) / spacing)));
            // Drape each sample on the edge's OWN plane (an edge lies on a single trapezoid, so that plane's heightfield
            // IS its surface): unlike a globally-closest query, an edge under a bridge stays on the ground.
            const uint32_t plane = ln.a.zplane; // == ln.b.zplane: both verts come from the same trapezoid
            auto surfaceZ = [&](float x, float y, float fallback) -> float {
                const float a = TerrainDrape::QueryAltAt(x, y, plane);
                if (a != 0.f) return a;                                      // edge's plane has floor here (the common case)
                const float c = TerrainDrape::ClosestZ(x, y, num_planes, fallback); // only at an edge lip with no plane surface
                return c == ALTITUDE_UNKNOWN ? fallback : c;
            };
            float prev = surfaceZ(ln.a.x, ln.a.y, 0.f);
            float px = ln.a.x, py = ln.a.y, pz = prev;
            for (int s = 1; s <= steps; ++s) {
                const float t = static_cast<float>(s) / static_cast<float>(steps);
                const float x = ln.a.x + dx * t, y = ln.a.y + dy * t;
                const float z = surfaceZ(x, y, prev);
                b.staging.push_back({px, py, pz, ln.color}); // LINELIST: each consecutive pair is one sub-segment
                b.staging.push_back({x, y, z, ln.color});
                px = x; py = y; pz = z; prev = z;
            }
        }
        if (b.build_cursor >= b.lines.size()) {
            // Staging complete: swap it in as the live, drawn set (atomic — no blank frame).
            b.verts.swap(b.staging);
            b.staging.clear();
            b.map_id = b.pending_map;
            b.building = false;
            b.vb_dirty = true;
        }
    }

    // (Re)create and upload the batch VB when it grew or its contents changed.
    bool EnsureNavmeshBatchVb(IDirect3DDevice9* device)
    {
        auto& b = navmesh_batch;
        const size_t need = b.verts.size();
        if (need < 2) return false;
        if (!b.vb || b.vb_cap < need) {
            if (b.vb) { b.vb->Release(); b.vb = nullptr; }
            const size_t cap = need + need / 2; // headroom so the growing build doesn't reallocate every frame
            if (device->CreateVertexBuffer(static_cast<UINT>(cap * sizeof(D3DVertex)), D3DUSAGE_WRITEONLY, D3DFVF_CUSTOMVERTEX, D3DPOOL_MANAGED, &b.vb, nullptr) != D3D_OK) {
                b.vb_cap = 0;
                return false;
            }
            b.vb_cap = cap;
            b.vb_dirty = true;
        }
        if (b.vb_dirty) {
            void* mem = nullptr;
            // flags=0, not D3DLOCK_DISCARD: DISCARD needs D3DUSAGE_DYNAMIC but this is MANAGED (like RiverModule's VB), and the batch is rebuilt rarely (once per map).
            if (b.vb->Lock(0, static_cast<UINT>(need * sizeof(D3DVertex)), &mem, 0) != D3D_OK || !mem) return false;
            memcpy(mem, b.verts.data(), need * sizeof(D3DVertex));
            b.vb->Unlock();
            b.vb_dirty = false;
        }
        return true;
    }

    // Draw the whole navmesh as one line list (called inside the shared world pipeline, with the compass stencil).
    void DrawNavmeshBatch(IDirect3DDevice9* device, GW::Constants::MapID map_id)
    {
        auto& b = navmesh_batch;
        if (b.map_id != map_id || b.verts.size() < 2) return;
        if (!EnsureNavmeshBatchVb(device)) return;
        const BOOL dotted_off[1] = {FALSE};
        device->SetPixelShaderConstantB(0, dotted_off, 1);
        if (device->SetStreamSource(0, b.vb, 0, sizeof(D3DVertex)) != D3D_OK) return;
        device->DrawPrimitive(D3DPT_LINELIST, 0, static_cast<UINT>(b.verts.size() / 2));
    }

    struct TrailSample {
        float x, y, z, remaining;
    };

    struct Firefly {
        float x, y, z, dir_x, dir_y, life;
        double born;
        int seed;
    };

    struct QuestTrail {
        GW::Constants::MapID map_id{};
        std::vector<TrailSample> samples;
        size_t draped = 0;
        size_t head = 0;
        unsigned int color = 0;
        float density = 1.f;
        float life = 3.75f;
        float goal_x = 0.f, goal_y = 0.f;
        std::vector<Firefly> fireflies;
        float spawn_budget = 0.f;
        float spawn_cursor = 0.f;
        int next_seed = 0;
        double last_clock = 0.0;
    };
    QuestTrail quest_trail;
    std::mutex quest_trail_mutex;
    std::atomic<bool> quest_trail_active = false;

    float Hash01(const int k)
    {
        auto h = static_cast<uint32_t>(k) * 2654435761u;
        h ^= h >> 15;
        h *= 2246822519u;
        h ^= h >> 13;
        return static_cast<float>(h & 0xFFFFFF) / 16777216.f;
    }

    float SmoothStep(const float edge, const float x)
    {
        const auto t = std::clamp(x / edge, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    DWORD WithAlpha(const unsigned int color, const float alpha)
    {
        const auto base = static_cast<float>(color >> 24) / 255.f;
        const auto a = static_cast<DWORD>(std::clamp(alpha * base, 0.f, 1.f) * 255.f);
        return (color & 0x00FFFFFF) | (a << 24);
    }

    DWORD Brighten(const unsigned int color)
    {
        const auto mix = [color](const int shift) { return ((((color >> shift) & 0xFF) + 0xFF) / 2) << shift; };
        return (color & 0xFF000000) | mix(16) | mix(8) | mix(0);
    }

    struct BillboardAxes {
        DirectX::XMFLOAT3 right{1.f, 0.f, 0.f};
        DirectX::XMFLOAT3 up{0.f, 0.f, -1.f};
    };

    BillboardAxes CameraFacingAxes()
    {
        BillboardAxes axes;
        const auto cam = GW::CameraMgr::GetCamera();
        if (!cam) return axes;
        const auto forward = DirectX::XMVector3Normalize(DirectX::XMVectorSet(cam->look_at_target.x - cam->position.x, cam->look_at_target.y - cam->position.y, cam->look_at_target.z - cam->position.z, 0.f));
        const auto right = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(forward, DirectX::XMVectorSet(0.f, 0.f, -1.f, 0.f)));
        if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(right)) < 1e-6f) return axes;
        DirectX::XMStoreFloat3(&axes.right, right);
        DirectX::XMStoreFloat3(&axes.up, DirectX::XMVector3Cross(right, forward));
        return axes;
    }

    void AddGlowDisc(std::vector<D3DVertex>& tris, const BillboardAxes& axes, const float x, const float y, const float z, const float radius, const DWORD center, const DWORD rim)
    {
        constexpr int segments = 10;
        constexpr auto step = DirectX::XM_2PI / static_cast<float>(segments);
        for (int i = 0; i < segments; i++) {
            const auto a0 = step * static_cast<float>(i);
            const auto a1 = step * static_cast<float>(i + 1);
            const auto c0 = std::cos(a0) * radius, s0 = std::sin(a0) * radius;
            const auto c1 = std::cos(a1) * radius, s1 = std::sin(a1) * radius;
            tris.emplace_back(x, y, z, center);
            tris.emplace_back(x + axes.right.x * c0 + axes.up.x * s0, y + axes.right.y * c0 + axes.up.y * s0, z + axes.right.z * c0 + axes.up.z * s0, rim);
            tris.emplace_back(x + axes.right.x * c1 + axes.up.x * s1, y + axes.right.y * c1 + axes.up.y * s1, z + axes.right.z * c1 + axes.up.z * s1, rim);
        }
    }

    void DrapeQuestTrail(QuestTrail& trail, const float seed_z)
    {
        if (trail.draped >= trail.samples.size()) return;
        auto* nav = PathfindingWindow::GetResidentNavMesh();
        const GW::PathingMapArray* pathing_map = GW::Map::GetPathingMap();
        const auto num_planes = pathing_map ? static_cast<uint32_t>(pathing_map->size()) : 0u;
        auto prev = trail.draped ? trail.samples[trail.draped - 1].z : seed_z;
        const auto end = std::min(trail.samples.size(), trail.draped + 256);
        for (; trail.draped < end; trail.draped++) {
            auto& sample = trail.samples[trail.draped];
            auto z = ALTITUDE_UNKNOWN;
            if (nav) z = nav->DrapeHeightAt(sample.x, sample.y, prev);
            else if (num_planes) z = TerrainDrape::ClosestZ(sample.x, sample.y, num_planes, prev);
            if (z == ALTITUDE_UNKNOWN) z = prev;
            prev = sample.z = z;
        }
    }

    // Fireflies stay where they spawned, so a re-plotted route never moves the ones already alive.
    void DrawQuestTrail(IDirect3DDevice9* device, const GW::Constants::MapID map_id)
    {
        if (!quest_trail_active) return;
        const auto player = GW::Agents::GetControlledCharacter();
        if (!player) return;
        std::lock_guard lock(quest_trail_mutex);
        auto& trail = quest_trail;
        if (trail.map_id != map_id) {
            trail.fireflies.clear();
            return;
        }

        const auto clock_s = static_cast<double>(TIMER_INIT()) / 1000.0;
        const auto dt = trail.last_clock > 0.0 ? std::clamp(static_cast<float>(clock_s - trail.last_clock), 0.f, 0.1f) : 0.f;
        trail.last_clock = clock_s;
        std::erase_if(trail.fireflies, [clock_s](const Firefly& f) { return clock_s - f.born >= f.life; });

        constexpr float drift_speed = 30.f;
        const auto spacing = 70.f / std::clamp(trail.density, 0.25f, 3.f);
        const auto life = std::clamp(trail.life, 1.f, 8.f);

        DrapeQuestTrail(trail, player->z);
        if (trail.samples.size() >= 2 && trail.draped >= 2) {
            const auto distance_sqr = [player](const TrailSample& sample) {
                const auto dx = sample.x - player->pos.x;
                const auto dy = sample.y - player->pos.y;
                return dx * dx + dy * dy;
            };
            trail.head = std::min(trail.head, trail.draped - 1);
            auto best = trail.head;
            for (auto i = trail.head; i < std::min(trail.draped, trail.head + 96); i++) {
                if (distance_sqr(trail.samples[i]) < distance_sqr(trail.samples[best])) best = i;
            }
            trail.head = best;

            const auto head_remaining = trail.samples[trail.head].remaining;
            const auto min_remaining = std::max(trail.samples[trail.draped - 1].remaining, head_remaining - 3000.f);
            const auto visible = head_remaining - min_remaining;
            const auto prewarm = trail.fireflies.empty();
            trail.spawn_budget += prewarm ? visible / spacing * 0.9f : dt * visible / spacing / life;
            while (trail.spawn_budget >= 1.f && trail.fireflies.size() < 2000) {
                trail.spawn_budget -= 1.f;
                trail.spawn_cursor = std::fmod(trail.spawn_cursor + 0.6180339f, 1.f);
                const auto remaining = min_remaining + trail.spawn_cursor * visible;
                auto i = std::min(trail.head + 1, trail.draped - 1);
                while (i < trail.draped - 1 && trail.samples[i].remaining > remaining) i++;
                const auto& a = trail.samples[i - 1];
                const auto& b = trail.samples[i];
                const auto span = a.remaining - b.remaining;
                const auto t = span > 0.f ? std::clamp((a.remaining - remaining) / span, 0.f, 1.f) : 0.f;
                const auto dx = b.x - a.x, dy = b.y - a.y;
                const auto len = std::sqrt(dx * dx + dy * dy);
                const auto dir_x = len > 0.f ? dx / len : 0.f;
                const auto dir_y = len > 0.f ? dy / len : 0.f;
                const auto seed = trail.next_seed++;
                const auto lateral = (Hash01(seed + 104729) - 0.5f) * 70.f;
                const auto firefly_life = life * (0.85f + 0.3f * Hash01(seed));
                const auto born = prewarm ? clock_s - Hash01(seed + 7919) * firefly_life : clock_s;
                trail.fireflies.push_back({a.x + dx * t - dir_y * lateral, a.y + dy * t + dir_x * lateral, a.z + (b.z - a.z) * t, dir_x, dir_y, firefly_life, born, seed});
            }
        }
        if (trail.fireflies.empty()) {
            quest_trail_active = trail.samples.size() >= 2;
            return;
        }

        const auto now = static_cast<float>(std::fmod(clock_s, 3600.0));
        const auto axes = CameraFacingAxes();
        static std::vector<D3DVertex> tris;
        tris.clear();
        for (const auto& f : trail.fireflies) {
            const auto age = static_cast<float>(clock_s - f.born);
            const auto k = static_cast<float>(f.seed);
            const auto wander = std::sin(now * 1.3f + k) * 12.f;
            const auto x = f.x + f.dir_x * drift_speed * age - f.dir_y * wander;
            const auto y = f.y + f.dir_y * drift_speed * age + f.dir_x * wander;
            const auto ahead_of_player = (x - player->pos.x) * f.dir_x + (y - player->pos.y) * f.dir_y;
            const auto to_goal = std::sqrt((x - trail.goal_x) * (x - trail.goal_x) + (y - trail.goal_y) * (y - trail.goal_y));
            const auto fade = SmoothStep(300.f, ahead_of_player) * SmoothStep(500.f, to_goal);
            if (fade <= 0.f) continue;
            const auto envelope = std::sin(DirectX::XM_PI * age / f.life);
            const auto twinkle = 0.75f + 0.25f * std::sin(now * 5.f + k * 1.7f);
            const auto alpha = envelope * fade * twinkle;
            const auto lift = 55.f + 25.f * Hash01(f.seed + 31337) + 20.f * std::sin(now * 1.6f + k * 0.9f);
            const auto z = f.z - z_lift - lift;
            const auto core = 6.f + 6.f * envelope;
            AddGlowDisc(tris, axes, x, y, z, core * 7.f, WithAlpha(trail.color, 0.16f * alpha), WithAlpha(trail.color, 0.f));
            AddGlowDisc(tris, axes, x, y, z, core * 2.6f, WithAlpha(trail.color, 0.45f * alpha), WithAlpha(trail.color, 0.f));
            AddGlowDisc(tris, axes, x, y, z, core, WithAlpha(Brighten(trail.color), alpha), WithAlpha(Brighten(trail.color), 0.f));
        }
        if (tris.size() < 3) return;

        const BOOL dotted_off[1] = {FALSE};
        device->SetPixelShaderConstantB(0, dotted_off, 1);
        device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
        device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(tris.size() / 3), tris.data(), sizeof(D3DVertex));
        device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    }

    std::vector<GW::GamePos> circular_points_from_marker(const GW::GamePos& marker, const float size)
    {
        std::vector<GW::GamePos> points{};
        constexpr float pi = DirectX::XM_PI;
        constexpr size_t num_points_per_circle = 48;
        constexpr auto slice = 2.0f * pi / static_cast<float>(num_points_per_circle);
        for (auto i = 0u; i < num_points_per_circle; i++) {
            const auto angle = slice * static_cast<float>(i);
            points.emplace_back(marker.x + size * std::cos(angle), marker.y + size * std::sin(angle), marker.zplane);
        }
        points.push_back(points.at(0)); // close the loop
        return points;
    }

    GameWorldRenderer::GenericPolyRenderable* find_matching_poly(const GameWorldRenderer::GenericPolyRenderable& poly_to_find)
    {
        // Reuse an already-plotted poly (keeps its draped vertex buffer) via the prebuilt index — O(1) average instead of an O(N) scan, so a full sync is O(N) not O(N^2).
        const auto range = renderable_index.equal_range(PolyMatchKey(poly_to_find));
        for (auto it = range.first; it != range.second; ++it) {
            auto& check = renderables[it->second];
            if (!(check.map_id == poly_to_find.map_id
                  && check.col == poly_to_find.col
                  && check.filled == poly_to_find.filled
                  && check.points.size() == poly_to_find.points.size()))
                continue;
            bool same = true;
            for (size_t i = 0; i < check.points.size(); i++) {
                if (check.points[i] != poly_to_find.points[i]) { same = false; break; }
            }
            if (same) {
                renderable_index.erase(it); // consume: the caller moves-from it, so it can't be claimed twice
                return &check;
            }
        }
        return nullptr;
    }

    // Compute vertex altitudes (once, requires the correct map) then upload to the device buffer.
    bool AddPolyToDevice(GameWorldRenderer::GenericPolyRenderable& poly, IDirect3DDevice9* device)
    {
        if (poly.vb)
            return true; // vb exists => altitudes already done
        auto& vertices = poly.vertices;
        if (poly.vertices_processed == vertices.size())
            return true;
        const GW::PathingMapArray* pathing_map = GW::Map::GetPathingMap();
        if (!pathing_map || pathing_map->size() == 0)
            return false;
        const uint32_t num_planes = static_cast<uint32_t>(pathing_map->size());

        if (poly.filled) {
            // Filled shapes are an earcut triangle soup (no vertex order), so no continuity: drape each vertex on the highest surface among the shape's own planes.
            std::vector<uint32_t> candidate_planes;
            for (const auto& pt : poly.points) {
                if (std::ranges::find(candidate_planes, pt.zplane) == candidate_planes.end())
                    candidate_planes.push_back(pt.zplane);
            }
            for (size_t i = poly.vertices_processed; i < vertices.size(); i++, poly.vertices_processed++)
                vertices[i].z = TerrainDrape::HighestZOnPlanes(vertices[i].x, vertices[i].y, candidate_planes);
        }
        else {
            auto* nav = PathfindingWindow::GetResidentNavMesh();
            GW::GamePos seed_pos = poly.points.empty() ? GW::GamePos{} : poly.points.front();
            float prev = TerrainDrape::QueryAltAt(seed_pos.x, seed_pos.y, seed_pos.zplane);
            if (prev == 0.f) prev = TerrainDrape::ClosestZ(seed_pos.x, seed_pos.y, num_planes, -1.0e9f); // highest surface
            for (size_t i = poly.vertices_processed; i < vertices.size(); i++, poly.vertices_processed++) {
                float z;
                if (nav) {
                    z = nav->DrapeHeightAt(vertices[i].x, vertices[i].y, prev);
                    if (z == ALTITUDE_UNKNOWN) z = prev; // over a gap with no walkable poly: hold height, don't sink to the ground
                }
                else {
                    z = TerrainDrape::ClosestZ(vertices[i].x, vertices[i].y, num_planes, prev); // navmesh not built yet
                }
                if (z != ALTITUDE_UNKNOWN) prev = z;
                vertices[i].z = z;
            }
        }

        // Backfill no-data vertices by holding the last known altitude so the line never spikes off-screen.
        float fill = ALTITUDE_UNKNOWN;
        for (const auto& v : vertices)
            if (v.z != ALTITUDE_UNKNOWN) { fill = v.z; break; }
        if (fill != ALTITUDE_UNKNOWN) {
            float last = fill;
            for (auto& v : vertices) {
                if (v.z == ALTITUDE_UNKNOWN) v.z = last;
                else last = v.z;
            }
            // After backfill so the sentinel is never lifted (the compare above is exact).
            for (auto& v : vertices) v.z -= z_lift;
        }

        auto res = device->CreateVertexBuffer(vertices.size() * sizeof(D3DVertex), D3DUSAGE_WRITEONLY, D3DFVF_CUSTOMVERTEX, D3DPOOL_MANAGED, &poly.vb, nullptr);
        if (res != S_OK) {
            poly.vb = nullptr;
            return false;
        }

        void* mem_loc = nullptr;
        res = poly.vb->Lock(0, vertices.size() * sizeof(D3DVertex), &mem_loc, 0);
        if (res != S_OK || !mem_loc) {
            poly.vb->Release();
            poly.vb = nullptr;
            return false;
        }

        memcpy(mem_loc, vertices.data(), vertices.size() * sizeof(D3DVertex));
        poly.vb->Unlock();
        return true;
    }
} // namespace

GameWorldRenderer::GenericPolyRenderable::GenericPolyRenderable(
    const GW::Constants::MapID map_id,
    const std::vector<GW::GamePos>& points,
    const unsigned int col,
    const bool filled) noexcept
    : map_id(map_id),
      col(col),
      points(points),
      filled(filled) {}

GameWorldRenderer::GenericPolyRenderable::~GenericPolyRenderable() noexcept
{
    if (vb != nullptr) {
        vb->Release();
        vb = nullptr;
    }
}

void GameWorldRenderer::GenericPolyRenderable::Draw(IDirect3DDevice9* device)
{
    if (vertices.empty()) {
        if (filled && points.size() >= 3) { // need >= 3 points for one triangle
            std::vector<GW::GamePos> lerp_points{};
            for (size_t i = 0; i < points.size(); i++) {
                if (!lerp_points.empty() && lerp_steps_per_line > 0) {
                    for (auto j = 1u; j < lerp_steps_per_line; j++) {
                        const float div = static_cast<float>(j) / static_cast<float>(lerp_steps_per_line);
                        auto split = lerp(points[i], points[i - 1], div);
                        lerp_points.emplace_back(split.x, split.y, points[i].zplane);
                    }
                }
                lerp_points.push_back(points[i]);
            }
            const std::vector<unsigned> indices = mapbox::earcut<unsigned>(std::vector{{lerp_points}});
            for (size_t i = 0; i < indices.size(); i++) {
                const auto& pt = lerp_points[indices[i]];
                vertices.emplace_back(pt.x, pt.y, ALTITUDE_UNKNOWN, col);
            }
        }
        else {
            // Sample each segment ~every 50 gwinches so a slope/stairs/bridge between hops follows the surface instead of a straight chord; lerp_steps_per_line is the floor. Plane draping is resolved in AddPolyToDevice.
            constexpr float sample_spacing = 50.f;
            for (size_t i = 0; i < points.size(); i++) {
                const auto& pt = points[i];
                if (!vertices.empty()) {
                    const float dx = points[i].x - points[i - 1].x, dy = points[i].y - points[i - 1].y;
                    const auto steps = std::max(lerp_steps_per_line, static_cast<unsigned>(std::sqrt(dx * dx + dy * dy) / sample_spacing));
                    for (auto j = 1u; j < steps; j++) {
                        const auto div = static_cast<float>(j) / static_cast<float>(steps);
                        const auto split = lerp(points[i], points[i - 1], div);
                        vertices.emplace_back(split.x, split.y, ALTITUDE_UNKNOWN, col);
                    }
                }
                vertices.emplace_back(pt.x, pt.y, ALTITUDE_UNKNOWN, col);
            }
        }
    }

    if (!AddPolyToDevice(*this, device))
        return;

    if (from_player_pos && vertices.size() > 1) {
        // Any movement re-anchors: a distance threshold leaves the line's start trailing the player and snapping forward, which reads as jitter.
        // Standing still still costs nothing, and a few dozen vertices against the Y-row drape index is cheap per-frame.
        const auto player = GW::Agents::GetControlledCharacter();
        if (player && (!anchored || player->pos.x != anchor_x || player->pos.y != anchor_y)) {
            anchor_x = player->pos.x;
            anchor_y = player->pos.y;
            anchored = true;
            const float ex = vertices.back().x, ey = vertices.back().y;
            const GW::PathingMapArray* pathing_map = GW::Map::GetPathingMap();
            const uint32_t num_planes = pathing_map ? static_cast<uint32_t>(pathing_map->size()) : 0;
            const size_t last = vertices.size() - 1;
            auto* nav = PathfindingWindow::GetResidentNavMesh();
            float prev = player->z;
            for (size_t j = 0; j <= last; ++j) {
                const float t = static_cast<float>(j) / static_cast<float>(last);
                const float sx = player->pos.x + (ex - player->pos.x) * t;
                const float sy = player->pos.y + (ey - player->pos.y) * t;
                float z;
                if (nav) {
                    z = nav->DrapeHeightAt(sx, sy, prev);
                    if (z == ALTITUDE_UNKNOWN) z = prev; // gap with no walkable poly: hold height, don't sink to the ground
                }
                else {
                    z = num_planes ? TerrainDrape::ClosestZ(sx, sy, num_planes, prev) : ALTITUDE_UNKNOWN; // navmesh not built yet
                }
                if (z != ALTITUDE_UNKNOWN) prev = z; else z = prev;
                vertices[j].x = sx;
                vertices[j].y = sy;
                vertices[j].z = z - z_lift; // `prev` stays unlifted: it seeds the next drape query
            }

            void* mem_loc = nullptr;
            // flags=0, not D3DLOCK_DISCARD: DISCARD needs D3DUSAGE_DYNAMIC but this is MANAGED, so it's ignored and the lock serialises against the GPU.
            auto res = vb->Lock(0, vertices.size() * sizeof(D3DVertex), &mem_loc, 0);
            if (res == S_OK) {
                memcpy(mem_loc, vertices.data(), vertices.size() * sizeof(D3DVertex));
                vb->Unlock();
            }
        }
    }

    if (device->SetStreamSource(0, vb, 0, sizeof(D3DVertex)) != D3D_OK) {
        return;
    }

    const BOOL dotted_effect_constant[1] = {static_cast<BOOL>(use_dotted_effect)};
    if (device->SetPixelShaderConstantB(0, dotted_effect_constant, 1) != D3D_OK) {
        Log::Error("GameWorldRenderer: unable to SetPixelShaderConstantF#3, aborting render.");
        return;
    }

    // Guard the counts: an empty line would underflow vertices.size()-1 (size_t) and crash DrawPrimitive.
    if (filled) {
        if (vertices.size() >= 3) device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, vertices.size() / 3);
    }
    else if (vertices.size() >= 2) {
        device->DrawPrimitive(D3DPT_LINESTRIP, 0, vertices.size() - 1);
    }
}

void GameWorldRenderer::UpdateCompositorRegistration()
{
    // Register our under-UI draw with the shared compositor only while that mode is wanted; the
    // module's enabled state is handled by Initialize()/SignalTerminate().
    if (render_under_ui && !compositor_token) {
        compositor_token = GameWorldCompositor::RegisterDraw(&GameWorldRenderer::DrawInWorld);
    }
    else if (!render_under_ui && compositor_token) {
        GameWorldCompositor::UnregisterDraw(compositor_token);
        compositor_token = 0;
    }
}

// The actual world draw: sync markers, set up the shared world pipeline, draw (compass punched out).
// Invoked either by the compositor (under the UI) or by Render() (on top), never both in one frame.
void GameWorldRenderer::DrawInWorld(IDirect3DDevice9* device)
{
    if (GW::UI::GetIsWorldMapShowing()) {
        return;
    }
    if (need_sync_markers) {
        // Sync on the render thread: creating vertex buffers needs the D3D device.
        SyncAllMarkers();
    }
    StepNavmeshBatchBuild(); // advance the incremental, surface-draped navmesh line buffer (bounded per frame)
    if (renderables.empty() && navmesh_batch.verts.empty() && !quest_trail_active) {
        return;
    }

    // Snapshot the device state toolbox touches; restored unconditionally on exit (incl. error paths) so GW's later rendering isn't corrupted.
    const D3DStateGuard state_guard(device);

    if (GameWorldCompositor::SetupPipeline(device, occlude_behind_terrain, render_max_distance, fog_factor)) {
        const auto map_id = GW::Map::GetMapID();
        renderables_mutex.lock();

        // Bound first-time surface draping to a frame slice: AddPolyToDevice samples QueryAltitude per new line, so a burst of fresh edges would freeze the game thread; QueryAltitude can't run off-thread, so spread draping across frames. Already-draped renderables (cached vb) always draw.
        const auto drape_timer = TIMER_INIT();
        bool drape_budget_spent = false;

        auto draw_renderables = [&] {
            for (auto& renderable : renderables) {
                if (renderable.map_id != map_id) continue;
                if (renderable.vb == nullptr) { // first draw computes altitudes (heavy)
                    if (drape_budget_spent) continue; // out of time this frame; drape it next frame
                    renderable.Draw(device);
                    if (TIMER_DIFF(drape_timer) >= 2) drape_budget_spent = true;
                }
                else {
                    renderable.Draw(device);
                }
            }
            DrawNavmeshBatch(device, map_id); // batched navmesh overlay: one draw call, same pipeline + compass stencil
            DrawQuestTrail(device, map_id);
        };

        // GW draws the compass disc (world pass) and its frame (later HUD pass) separately, so the overlay lands between and bleeds across the minimap; stencil the disc out.
        float compass_cx, compass_cy, compass_radius;
        if (exclude_compass && GetCompassTerrainCircle(compass_cx, compass_cy, compass_radius)) {
            constexpr DWORD compass_stencil_bit = 0x80;
            MarkCompassStencil(device, compass_cx, compass_cy, compass_radius, compass_stencil_bit, true);

            // restore the programmable pipeline + render state the mark pass changed
            device->SetVertexShader(GameWorldCompositor::VertexShader());
            device->SetPixelShader(GameWorldCompositor::PixelShader());
            device->SetVertexDeclaration(GameWorldCompositor::VertexDeclaration());
            device->SetRenderState(D3DRS_COLORWRITEENABLE,
                                   D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE | D3DCOLORWRITEENABLE_ALPHA);
            device->SetRenderState(D3DRS_ZENABLE, occlude_behind_terrain ? D3DZB_TRUE : D3DZB_FALSE);

            // draw the overlay only where our bit is clear, i.e. outside the compass disc
            device->SetRenderState(D3DRS_STENCILENABLE, TRUE);
            device->SetRenderState(D3DRS_STENCILMASK, compass_stencil_bit);
            device->SetRenderState(D3DRS_STENCILREF, 0);
            device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
            device->SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
            device->SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
            device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);

            draw_renderables();

            // clear our bit back so GW's shared stencil is left exactly as we found it
            MarkCompassStencil(device, compass_cx, compass_cy, compass_radius, compass_stencil_bit, false);
            device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        }
        else {
            draw_renderables();
        }
        renderables_mutex.unlock();
    }
}

void GameWorldRenderer::Render(IDirect3DDevice9* device)
{
    if (render_under_ui && GameWorldCompositor::IsActive()) {
        return;
    }
    DrawInWorld(device);
}

void GameWorldRenderer::RegisterSettings(ToolboxModule* module)
{
    SettingsRegistry::RegisterField(module, "render_max_distance", &render_max_distance);
    SettingsRegistry::RegisterField(module, "lerp_steps_per_line", &lerp_steps_per_line);
    SettingsRegistry::RegisterField(module, "fog_factor", &fog_factor);
    SettingsRegistry::RegisterField(module, "occlude_behind_terrain", &occlude_behind_terrain);
    SettingsRegistry::RegisterField(module, "render_under_ui", &render_under_ui);
    SettingsRegistry::RegisterField(module, "exclude_compass", &exclude_compass);
    SettingsRegistry::RegisterField(module, "z_lift", &z_lift);
}

void GameWorldRenderer::OnSettingsLoaded()
{
    render_max_distance = std::max(render_max_distance, 10.0f);
    fog_factor = std::clamp(fog_factor, 0.0f, 1.0f);
    z_lift = std::clamp(z_lift, 0.0f, 200.0f);
    need_sync_markers = true;
    UpdateCompositorRegistration();
}

void GameWorldRenderer::DrawSettings()
{
    const auto red = ImGui::ColorConvertU32ToFloat4(Colors::Red());
    ImGui::TextColored(red, "Warning: This is a beta feature.");
    ImGui::Text("Note: custom markers are only rendered in-game if the option is enabled for a particular marker (check settings).");
    ImGui::DragFloat("Maximum render distance", &render_max_distance, 5.f, 0.f, 10000.f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::ShowHelp("Maximum distance to render custom markers on the in-game terrain.");
    need_sync_markers |= ImGui::DragInt("Interpolation granularity", reinterpret_cast<int*>(&lerp_steps_per_line), 1.0f, 0, 100, "%d", ImGuiSliderFlags_AlwaysClamp);
    ImGui::ShowHelp("Number of points to interpolate. Affects smoothness of rendering.");
    ImGui::DragFloat("Fog factor", &fog_factor, 0.1f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::ShowHelp("Scales from 0.0 (disabled) to 1.0");
    if (ImGui::DragFloat("Height lift", &z_lift, 0.5f, 0.f, 200.f, "%.1f", ImGuiSliderFlags_AlwaysClamp)) {
        // The lift is baked into each renderable's vertex buffer, so drop them and let the next sync re-drape.
        renderables_mutex.lock();
        renderables.clear();
        renderables_mutex.unlock();
        need_sync_markers = true;
    }
    ImGui::ShowHelp("Raise quest paths and other in-world overlays above the surface they're draped on, so they draw on top of the terrain instead of z-fighting it.");

    if (ImGui::Checkbox("Render under game UI", &render_under_ui)) {
        UpdateCompositorRegistration();
    }
    ImGui::ShowHelp("Draw overlays beneath the in-game UI (menus, party window, etc.) instead of on top.\n"
                    "Experimental: hooks GW's UI render pass. Turn off to restore the original on-top drawing.");
    if (render_under_ui) {
        if (GameWorldCompositor::HasFailed())
            ImGui::TextColored(red, "  under-UI hook FAILED to install - drawing on top.");
        else if (GameWorldCompositor::IsActive())
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Colors::Green()), "  under-UI hook active.");
        else
            ImGui::TextDisabled("  under-UI hook: not installed yet.");
    }

    ImGui::Checkbox("Keep clear of the compass", &exclude_compass);
    ImGui::ShowHelp("Don't draw in-world overlays over the in-game compass/minimap.\n"
                    "GW renders the compass terrain and its frame in separate passes, so overlays "
                    "would otherwise bleed across the inside of the minimap.");

    ImGui::Checkbox("Occlude behind terrain", &occlude_behind_terrain);
    ImGui::ShowHelp("Hide overlays behind walls, buildings and terrain using the game's depth buffer.");
}

void GameWorldRenderer::TriggerSyncAllMarkers()
{
    need_sync_markers = true;
}

void GameWorldRenderer::SetNavmeshLines(GW::Constants::MapID map_id, std::vector<BatchedLine> lines)
{
    // Render-thread only (called from PathfindingWindow::Draw, same thread as DrawInWorld) — no lock needed.
    // Start a NEW build into staging; the live `verts` keep drawing until it completes, so the swap is seamless.
    auto& b = navmesh_batch;
    b.pending_map = map_id;
    b.lines = std::move(lines);
    b.staging.clear();
    b.build_cursor = 0;
    b.building = true;
    navmesh_batch_capped_warned = false;
}

void GameWorldRenderer::SetNavmeshSampleSpacing(float gw)
{
    navmesh_sample_spacing = std::max(1.f, gw);
}

void GameWorldRenderer::RedrapeNavmesh()
{
    // Re-drape the current edge set (e.g. after the sample-spacing slider changed) without re-culling: restart the
    // incremental build from the existing source lines. No-op if nothing is loaded.
    auto& b = navmesh_batch;
    if (b.lines.empty()) return;
    b.pending_map = b.map_id;
    b.staging.clear();
    b.build_cursor = 0;
    b.building = true;
    navmesh_batch_capped_warned = false;
}

void GameWorldRenderer::SetNavmeshWorldMapLines(GW::Constants::MapID map_id, std::vector<BatchedLine> lines)
{
    navmesh_worldmap_lines = std::move(lines);
    navmesh_worldmap_map = map_id;
}

void GameWorldRenderer::ClearNavmeshLines()
{
    navmesh_batch.lines.clear();
    navmesh_batch.staging.clear();
    navmesh_batch.verts.clear();
    navmesh_batch.build_cursor = 0;
    navmesh_batch.building = false;
    navmesh_batch.map_id = GW::Constants::MapID::None;
    navmesh_batch.pending_map = GW::Constants::MapID::None;
    navmesh_batch.vb_dirty = true;
    navmesh_worldmap_lines.clear();
    navmesh_worldmap_map = GW::Constants::MapID::None;
}

const std::vector<GameWorldRenderer::BatchedLine>& GameWorldRenderer::GetNavmeshWorldMapLines() { return navmesh_worldmap_lines; }
GW::Constants::MapID GameWorldRenderer::GetNavmeshWorldMapMapId() { return navmesh_worldmap_map; }
float GameWorldRenderer::GetRenderMaxDistance() { return render_max_distance; }
bool GameWorldRenderer::GetOccludeBehindTerrain() { return occlude_behind_terrain; }

void GameWorldRenderer::Terminate()
{
    if (compositor_token) {
        GameWorldCompositor::UnregisterDraw(compositor_token);
        compositor_token = 0;
    }
    renderables.clear();
    if (navmesh_batch.vb) {
        navmesh_batch.vb->Release();
        navmesh_batch.vb = nullptr;
    }
    navmesh_batch.lines.clear();
    navmesh_batch.verts.clear();
    ToolboxModule::Terminate();
}

void GameWorldRenderer::SyncAllMarkers()
{
    renderables_mutex.lock();
    // Index the current renderables so the three Sync* passes match in O(1); find_matching_poly reads it.
    renderable_index.clear();
    renderable_index.reserve(renderables.size());
    for (size_t i = 0; i < renderables.size(); i++)
        renderable_index.emplace(PolyMatchKey(renderables[i]), i);

    auto lines = SyncLines();
    auto polys = SyncPolys();
    auto markers = SyncMarkers();
    renderable_index.clear();

    renderables.clear();
    renderables.reserve(lines.size() + polys.size() + markers.size());

    for (auto& line : lines) {
        renderables.push_back(std::move(line));
    }
    for (auto& poly : polys) {
        renderables.push_back(std::move(poly));
    }
    for (auto& marker : markers) {
        renderables.push_back(std::move(marker));
    }
    renderables_mutex.unlock();
    need_sync_markers = false;
}

GameWorldRenderer::RenderableVectors GameWorldRenderer::SyncLines()
{
    const auto& lines = Minimap::Instance().custom_renderer.GetLines();

    const auto map_id = GW::Map::GetMapID();

    RenderableVectors out;
    out.reserve(lines.size());
    for (const auto line : lines) {
        if (!(line->draw_on_terrain && line->visible)) {
            continue;
        }
        if (!(line->map == map_id || line->map == GW::Constants::MapID::None))
            continue;
        if (GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost && map_id == GW::Constants::MapID::Domain_of_Anguish && !line->draw_everywhere) {
            // don't draw normal lines in doa outpost
            continue;
        }
        std::vector points = {line->p1, line->p2};

        auto poly_to_add = GenericPolyRenderable(line->map, points, line->color, false);

        poly_to_add.from_player_pos = line->from_player_pos;
        poly_to_add.use_dotted_effect = line->created_by_toolbox && line->dotted;

        if (const auto found = find_matching_poly(poly_to_add)) {
            found->from_player_pos = poly_to_add.from_player_pos;
            found->use_dotted_effect = poly_to_add.use_dotted_effect;
            out.emplace_back(std::move(*found));
        }
        else {
            out.emplace_back(std::move(poly_to_add));
        }
    }
    return out;
}

GameWorldRenderer::RenderableVectors GameWorldRenderer::SyncPolys()
{
    const auto& polys = Minimap::Instance().custom_renderer.GetPolys();
    RenderableVectors out;

    const auto map_id = GW::Map::GetMapID();

    out.reserve(polys.size());
    for (const auto& poly : polys) {
        if (!(poly.draw_on_terrain && poly.visible && poly.points.size())) {
            continue;
        }
        if (!(poly.map == map_id || poly.map == GW::Constants::MapID::None))
            continue;
        if (GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost && map_id == GW::Constants::MapID::Domain_of_Anguish) {
            // don't draw normal polys in doa outpost
            continue;
        }
        const std::vector<GW::GamePos> pts(poly.points.begin(), poly.points.end());

        auto poly_to_add = GenericPolyRenderable(poly.map, pts, poly.color, poly.filled);

        if (const auto found = find_matching_poly(poly_to_add)) {
            out.emplace_back(std::move(*found));
        }
        else {
            out.emplace_back(std::move(poly_to_add));
        }
    }
    return out;
}

GameWorldRenderer::RenderableVectors GameWorldRenderer::SyncMarkers()
{
    const auto& markers = Minimap::Instance().custom_renderer.GetMarkers();

    const auto map_id = GW::Map::GetMapID();

    RenderableVectors out;
    out.reserve(markers.size());
    for (const auto& marker : markers) {
        if (!(marker.draw_on_terrain && marker.visible)) {
            continue;
        }
        if (!(marker.map == map_id || marker.map == GW::Constants::MapID::None)) {
            continue;
        }
        if (GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost && map_id == GW::Constants::MapID::Domain_of_Anguish) {
            // don't draw normal markers in doa outpost
            continue;
        }

        auto points = circular_points_from_marker(marker.pos, marker.size);

        const auto color = (marker.color & IM_COL32_A_MASK) == 0 ? CustomRenderer::color : marker.color;

        auto poly_to_add = GenericPolyRenderable(marker.map, points, color, marker.IsFilled());

        auto found = find_matching_poly(poly_to_add);

        if (found) {
            out.emplace_back(std::move(*found));
        }
        else {
            out.emplace_back(std::move(poly_to_add));
        }
    }
    return out;
}

// ===========================================================================
// ToolboxModule lifecycle (own settings section / JSON file, separate from Minimap)
// ===========================================================================

void GameWorldRenderer::Initialize()
{
    ToolboxModule::Initialize(); // registers DrawSettingsInternal() under "In-game rendering"
    // Register fields against this module so they persist in their own section, not under the Minimap.
    RegisterSettings(this);
    UpdateCompositorRegistration();
}

void GameWorldRenderer::LoadSettings(SettingsDoc& doc, ToolboxIni* legacy)
{
    ToolboxModule::LoadSettings(doc, legacy);
    OnSettingsLoaded();
}

void GameWorldRenderer::DrawSettingsInternal()
{
    DrawSettings();
}

void GameWorldRenderer::SetQuestTrail(const std::vector<GW::GamePos>& points, const unsigned int color, const float density, const float life)
{
    std::lock_guard lock(quest_trail_mutex);
    auto& trail = quest_trail;
    trail.samples.clear();
    trail.draped = 0;
    trail.head = 0;
    if (trail.map_id != GW::Map::GetMapID()) trail.fireflies.clear();
    trail.map_id = GW::Map::GetMapID();
    trail.color = color;
    trail.density = density;
    trail.life = life;
    constexpr float sample_spacing = 40.f;
    for (size_t i = 0; i + 1 < points.size(); i++) {
        const auto& a = points[i];
        const auto& b = points[i + 1];
        const auto dx = b.x - a.x, dy = b.y - a.y;
        const auto steps = std::max(1, static_cast<int>(std::ceil(std::sqrt(dx * dx + dy * dy) / sample_spacing)));
        for (auto j = 0; j < steps; j++) {
            const auto t = static_cast<float>(j) / static_cast<float>(steps);
            trail.samples.push_back({a.x + dx * t, a.y + dy * t, ALTITUDE_UNKNOWN, 0.f});
        }
    }
    if (!points.empty()) {
        trail.samples.push_back({points.back().x, points.back().y, ALTITUDE_UNKNOWN, 0.f});
        trail.goal_x = points.back().x;
        trail.goal_y = points.back().y;
    }
    for (size_t i = trail.samples.size(); i-- > 1;) {
        const auto& next = trail.samples[i];
        auto& sample = trail.samples[i - 1];
        const auto dx = next.x - sample.x, dy = next.y - sample.y;
        sample.remaining = next.remaining + std::sqrt(dx * dx + dy * dy);
    }
    quest_trail_active = trail.samples.size() >= 2 || !trail.fireflies.empty();
}

void GameWorldRenderer::SetQuestTrailStyle(const unsigned int color, const float density, const float life)
{
    std::lock_guard lock(quest_trail_mutex);
    quest_trail.color = color;
    quest_trail.density = density;
    quest_trail.life = life;
}

void GameWorldRenderer::ClearQuestTrail()
{
    std::lock_guard lock(quest_trail_mutex);
    quest_trail.samples.clear();
    quest_trail.draped = 0;
    quest_trail.head = 0;
    quest_trail_active = !quest_trail.fireflies.empty();
}

void GameWorldRenderer::SignalTerminate()
{
    // Drop our under-UI draw the instant the module is disabled; the shared compositor removes its
    // hook once no module is registered. Render() stops being called too (gated on module enabled).
    if (compositor_token) {
        GameWorldCompositor::UnregisterDraw(compositor_token);
        compositor_token = 0;
    }
}
