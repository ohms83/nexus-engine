// Lightweight per-frame graphics profiler for draw-call composition analysis
#include "nexus/graphics/GraphicsProfiler.h"
#include "nexus/debug/LogDispatcher.h"

#include <unordered_set>
#include <unordered_map>
#include <atomic>
#include <format>
#include "nexus/container/Array.h"
#include <algorithm>
#include <string>

#include "tracy/Tracy.hpp"

USING_NAMESPACE_NXS;

DEFINE_LOG(GraphicsProfiler);

NXS_NAMESPACE
{
    namespace GraphicsProfiler
    {
    struct MaterialDrawData
    {
        uint32_t useCount = 0;
        uint32_t indices = 0;
        uint32_t instances = 0;
    };

    struct FrameData
    {
        std::unordered_set<uint32_t> programs;
        std::unordered_set<uint32_t> textures;
        std::unordered_map<uint32_t, uint32_t> programDraws; // programHandle -> drawCount
        std::unordered_map<uint32_t, MaterialDrawData> materialDraws; // materialId -> drawCount
        std::unordered_map<uint32_t, uint32_t> materialSwitch;
        uint32_t drawCalls = 0;
        uint64_t indices = 0;
        std::atomic<uint32_t> programBindEvents{0};
        std::atomic<uint32_t> textureBindEvents{0};
    };

    static thread_local FrameData s_frame;
    static thread_local bool s_isEnabled = false;

    void Enable(bool enable)
    {
        s_isEnabled = enable;
    }

    void BeginFrame()
    {
#ifdef NXS_PROFILE_ENABLE
        ZoneScopedN("GraphicsProfiler_BeginFrame");
        if (!s_isEnabled) return;
        s_frame.programs.clear();
        s_frame.textures.clear();
        s_frame.programDraws.clear();
        s_frame.materialDraws.clear();
        s_frame.materialSwitch.clear();
        s_frame.drawCalls = 0;
        s_frame.indices = 0;
        s_frame.programBindEvents.store(0);
        s_frame.textureBindEvents.store(0);
#endif
    }

    void EndFrameAndReport()
    {
#ifdef NXS_PROFILE_ENABLE
        ZoneScopedN("GraphicsProfiler_EndFrameAndReport");
        if (!s_isEnabled) return;

        // Create top-N lists for programs and materials
        Array<std::pair<uint32_t, uint32_t>> progList;
        progList.reserve(s_frame.programDraws.size());
        for (auto &p : s_frame.programDraws) progList.emplace_back(p.first, p.second);
        std::sort(progList.begin(), progList.end(), [](auto &a, auto &b){ return a.second > b.second; });

        Array<std::pair<uint32_t, MaterialDrawData>> matList;
        matList.reserve(s_frame.materialDraws.size());
        for (auto &m : s_frame.materialDraws) matList.emplace_back(m.first, m.second);
        std::sort(matList.begin(), matList.end(), [](auto &a, auto &b){ return a.second.useCount > b.second.useCount; });

        Array<std::pair<uint32_t, uint32_t>> matSwitchingList;
        matSwitchingList.reserve(s_frame.materialSwitch.size());
        for (auto &p : s_frame.materialSwitch) matSwitchingList.emplace_back(p.first, p.second);
        std::sort(matSwitchingList.begin(), matSwitchingList.end(), [](auto &a, auto &b){ return a.second > b.second; });

        std::string topProg = "";
        for (size_t i=0; i<std::min<size_t>(5, progList.size()); ++i)
        {
            topProg += std::format("[{}]={}, ", progList[i].first, progList[i].second);
        }

        std::string topMat = "";
        for (size_t i=0; i<std::min<size_t>(5, matList.size()); ++i)
        {
            const auto& matData = matList[i];
            topMat += std::format("[{}]={}, ", matData.first, matData.second.useCount);
        }

        LOG_INFO(LogGraphicsProfiler, std::format(
            "Frame Composition: drawCalls={}, uniquePrograms={}, uniqueTextures={}, uniqueMaterial={} "
            "indices={}, programBindEvents={}, textureBindEvents={}\nTopPrograms: {}\nTopMaterials: {}",
            s_frame.drawCalls,
            s_frame.programs.size(),
            s_frame.textures.size(),
            s_frame.materialSwitch.size(),
            s_frame.indices,
            s_frame.programBindEvents.load(),
            s_frame.textureBindEvents.load(),
            topProg,
            topMat));

        if (!matSwitchingList.empty() && matSwitchingList[0].second > 1)
        {
            // Report material batching failure.
            std::string matListStr = "";
            for (const auto& mat : matSwitchingList)
            {
                matListStr += std::format("[{}]={}, ", mat.first, mat.second);
            }
            LOG_WARNING(LogGraphicsProfiler, std::format("Material batching failure detected: {}", matListStr));
        }
#endif
    }

    void RecordProgramBind(uint32_t programHandle)
    {
#ifdef NXS_PROFILE_ENABLE
        ZoneScopedN("GraphicsProfiler_RecordProgramBind");
        if (!s_isEnabled || programHandle == 0) return;
        s_frame.programs.insert(programHandle);
        s_frame.programBindEvents.fetch_add(1);
#endif
    }

    void RecordMaterialSwitching(uint32_t materialId)
    {
#ifdef NXS_PROFILE_ENABLE
        ZoneScopedN("GraphicsProfiler_RecordMaterialSwitching");
        if (!s_isEnabled || materialId == 0) return;
        s_frame.materialSwitch[materialId] += 1;
#endif
    }

    void RecordProgramDraw(uint32_t programHandle, uint32_t indexCount, uint32_t instanceCount)
    {
#ifdef NXS_PROFILE_ENABLE
        ZoneScopedN("GraphicsProfiler_RecordProgramDraw");
        if (!s_isEnabled || programHandle == 0) return;
        s_frame.programDraws[programHandle] += 1;
#endif
    }

    void RecordTextureBind(uint32_t textureHandle)
    {
#ifdef NXS_PROFILE_ENABLE
        ZoneScopedN("GraphicsProfiler_RecordTextureBind");
        if (!s_isEnabled || textureHandle == 0) return;
        s_frame.textures.insert(textureHandle);
        s_frame.textureBindEvents.fetch_add(1);
#endif
    }

    void RecordMaterialDraw(uint32_t materialId, uint32_t indexCount, uint32_t instanceCount)
    {
#ifdef NXS_PROFILE_ENABLE
        ZoneScopedN("GraphicsProfiler_RecordMaterialDraw");
        if (!s_isEnabled || materialId == 0) return;

        auto& materialDrawData = s_frame.materialDraws[materialId];
        materialDrawData.useCount += 1;
        materialDrawData.indices += indexCount;
        materialDrawData.instances += instanceCount;
#endif
    }

    void RecordDrawCall(uint32_t indexCount, uint32_t instanceCount)
    {
#ifdef NXS_PROFILE_ENABLE
        ZoneScopedN("GraphicsProfiler_RecordDrawCall");
        if (!s_isEnabled) return;
        s_frame.drawCalls++;
        s_frame.indices += static_cast<uint64_t>(indexCount) * static_cast<uint64_t>(instanceCount);
#endif
    }
    }
}
