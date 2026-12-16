#pragma once

#include "nexus/NxsDefine.h"

NXS_NAMESPACE
{
    class Scene;
    class SceneNode;
    class IPartitionArea;

    namespace SceneProfiler
    {
        void Begin(const Scene& scene);
        void EndAndReport();
        void BeginQuery(const std::string&  name);
        void EndQuery();
        bool IsProfiling();

        void RecordNodeCulled(const SceneNode& culledNode);
        void RecordPartitionCulled(const IPartitionArea& culledPartition);
    }
}