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
            uint32_t numNodeCulled = 0;
            uint32_t numPartitionCulled = 0;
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
            s_profiling = true;
            ProfileData data{ scene.GetName() };

            scene.VisitDescendants([&data](const SceneNode& node) {
                data.numNode++;
                if (node.GetComponent<MeshComponent>()) data.numMeshes++;
            });

            auto partition = scene.GetPartition();
            NXS_ASSERT(partition); // This shouldn't happen.
            partition->GetRootNode().Traverse([&data](const IPartitionArea& part) {
                data.numPartitions++;
                return true;
            });

            s_data = std::move(data);
        }

        void EndAndReport()
        {
            if (!s_profiling) return;
            s_profiling = false;

            LOG_DEBUG(LogSceneProfiler, std::format("Scene stats: scene={} numNode={} numMeshes={} numPartitions={}",
                s_data.scneneName,
                s_data.numNode,
                s_data.numMeshes,
                s_data.numPartitions
            ));

            LOG_DEBUG(LogSceneProfiler, "===== Query Data ====");
            for (const auto query : s_data.queryData)
            {
                const auto report = std::format("  [{}] numPartitionCulled={} numNodeCulled={}",
                    query.name,
                    query.numPartitionCulled,
                    query.numNodeCulled
                );
                LOG_DEBUG(LogSceneProfiler, report);
            }
        }

        QueryData& TopQuery()
        {
            NXS_ASSERT(!s_queryStack.empty());
            return s_queryStack.top();
        }
        
        void BeginQuery(const std::string&  name)
        {
            if (!s_profiling) return;
            QueryData data {name};
            s_queryStack.emplace(QueryData {name});
        }

        void EndQuery()
        {
            if (!s_profiling || s_queryStack.empty()) return;
            s_data.queryData.push_back(TopQuery());
            s_queryStack.pop();
        }
        void RecordNodeCulled(const SceneNode& culledNode)
        {
            if (!s_profiling || s_queryStack.empty()) return;
            TopQuery().numNodeCulled++;
        }

        void RecordPartitionCulled(const IPartitionArea& culledPartition)
        {
            if (!s_profiling || s_queryStack.empty()) return;

            uint32_t numPartitionCulled = 0;
            culledPartition.Traverse([&numPartitionCulled](const IPartitionArea& part) {
                numPartitionCulled++;
                return true;
            });
            auto& query = TopQuery();
            query.numNodeCulled += culledPartition.GetAllNodes().size();
            query.numPartitionCulled += numPartitionCulled;
        }
    }
}