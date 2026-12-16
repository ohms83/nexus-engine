#include "nexus/scene/SceneProfiler.h"
#include "nexus/scene/Scene.h"
#include "nexus/scene/ScenePartition.h"
#include "nexus/scene/component/MeshComponent.h"
#include "nexus/container/Array.h"

#include <stack>

DEFINE_LOG(SceneProfiler);

NXS_NAMESPACE
{
    namespace SceneProfiler
    {
        /**
         * @brief Scene query data
         * 
         */
        struct QueryData
        {
            std::string name;
            uint32_t numPartitionCulled = 0;
            HashSet<Identifier> culledNodes;
            HashSet<Identifier> returnedNodes;
        };

        struct ProfileData
        {
            std::string scneneName;
            uint32_t numNode = 0;
            uint32_t numMeshes = 0;
            uint32_t numPartitions = 0;
            Array<QueryData> queryData;
        };

        static thread_local bool s_profiling = false;
        static thread_local ProfileData s_data{};
        static thread_local std::stack<QueryData> s_queryStack;

        bool IsProfiling()
        {
            return s_profiling;
        }

        void Begin(const Scene& scene)
        {
#ifdef NXS_PROFILE_ENABLE
            s_profiling = true;
            s_queryStack = {};
            ProfileData data{ scene.GetName() };

            scene.VisitDescendants([&data](const SceneNode& node) {
                data.numNode++;
                if (node.GetComponent<MeshComponent>()) data.numMeshes++;
            });

            auto partition = scene.GetPartition();
            if (partition)
            {
                partition->GetRootNode().Traverse([&data](const IPartitionArea&) {
                    data.numPartitions++;
                    return true;
                });
            }

            s_data = std::move(data);
#endif
        }

        void EndAndReport()
        {
#ifdef NXS_PROFILE_ENABLE
            if (!s_profiling) return;
            s_profiling = false;

            LOG_DEBUG(LogSceneProfiler, std::format("Scene stats: scene={} numNode={} numMeshes={} numPartitions={}",
                s_data.scneneName,
                s_data.numNode,
                s_data.numMeshes,
                s_data.numPartitions
            ));

            LOG_DEBUG(LogSceneProfiler, "===== Query Data ====");
            for (const auto& query : s_data.queryData)
            {
                size_t numNodeCulled = 0;
                for (const auto id : query.culledNodes)
                {
                    if (!query.returnedNodes.contains(id)) ++numNodeCulled;
                }
                const auto report = std::format("  [{}] numPartitionCulled={} numNodeCulled={}",
                    query.name,
                    query.numPartitionCulled,
                    numNodeCulled
                );
                LOG_DEBUG(LogSceneProfiler, report);
            }
#endif
        }

        QueryData& TopQuery()
        {
#ifdef NXS_PROFILE_ENABLE
            NXS_ASSERT(!s_queryStack.empty());
            return s_queryStack.top();
#endif
        }
        
        void BeginQuery(const std::string& name)
        {
#ifdef NXS_PROFILE_ENABLE
            if (!s_profiling) return;
            s_queryStack.emplace(QueryData {name});
#endif
        }

        void EndQuery()
        {
#ifdef NXS_PROFILE_ENABLE
            if (!s_profiling || s_queryStack.empty()) return;
            s_data.queryData.push_back(std::move(TopQuery()));
            s_queryStack.pop();
#endif
        }
        void RecordNodeCulled(const SceneNode& culledNode)
        {
#ifdef NXS_PROFILE_ENABLE
            if (!s_profiling || s_queryStack.empty()) return;
            TopQuery().culledNodes.emplace(culledNode.GetId());
#endif
        }

        void RecordNodeReturned(const SceneNode& node)
        {
#ifdef NXS_PROFILE_ENABLE
            if (!s_profiling || s_queryStack.empty()) return;
            TopQuery().returnedNodes.emplace(node.GetId());
#endif
        }

        void RecordPartitionCulled(const IPartitionArea& culledPartition)
        {
#ifdef NXS_PROFILE_ENABLE
            if (!s_profiling || s_queryStack.empty()) return;

            uint32_t numPartitionCulled = 0;
            culledPartition.Traverse([&numPartitionCulled](const IPartitionArea& part) {
                numPartitionCulled++;
                return true;
            });
            auto& query = TopQuery();
            for (const auto* node : culledPartition.GetAllNodes())
            {
                if (node) query.culledNodes.emplace(node->GetId());
            }
            query.numPartitionCulled += numPartitionCulled;
#endif
        }
    }
}