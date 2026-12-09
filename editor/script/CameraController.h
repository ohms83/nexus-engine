#pragma once

#include "nexus/Nexus.h"

NXS_NAMESPACE
{
    namespace editor
    {
        class CameraController : public Script
        {
            IMPLEMENT_REFLECTION(CameraController, Script)
        public:
            using Base = Script;

            virtual ~CameraController() = default;

            void AcceptReflector(IReflector& reflector) override;
            MAYBE_UNUSED VariantData Serialize() const override;
            MAYBE_UNUSED bool Deserialize(const VariantData& data) override;

            float moveSpeed = 100.f;
            // Turn speed in degree per second.
            float turnSpeed = 30.f;

        private:
            void OnBegin() override;
            void OnUpdate(float dt) override;

            glm::vec3 m_moveVec {0};
            glm::vec3 m_turnVec {0};
            float m_pitchAngle = 0.0f;
        };
    }
}