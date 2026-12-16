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

        /// Records a rejected node; a node returned elsewhere in the same query is not counted as culled.
        void RecordNodeCulled(const SceneNode& culledNode);
        void RecordNodeReturned(const SceneNode& node);
        void RecordPartitionCulled(const IPartitionArea& culledPartition);
    }
}