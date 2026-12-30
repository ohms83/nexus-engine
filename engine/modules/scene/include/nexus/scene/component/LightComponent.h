//
// Created by nutta on 7/25/2025.
//

#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/core/Color.h"
#include "nexus/ecs/Component.h"

NXS_NAMESPACE
{
    enum class LightType
    {
        None = -1,
        Point,
        Directional,
        Num
    };

    struct AmbientLightComponent : public IComponent
    {
        IMPLEMENT_COMPONENT(AmbientLightComponent);

        void AcceptReflector(IReflector& reflector) override
        {
            reflector.SetMarker("Light");
            reflector.VisitColor3("Ambient Color", color);
        }

        VariantData Serialize() const override
        {
            auto data = Base::Serialize();
            data["color"] = color;
            return data;
        }

        MAYBE_UNUSED bool Deserialize(const VariantData& data) override
        {
            if (!Base::Deserialize(data)) return false;
            color = CAST<Color3F>(data["color"].GetVec3());
            return true;
        }

        Color3F color {};
    };

    struct LightProperties : public IComponent
    {
        IMPLEMENT_COMPONENT(LightProperties);

        LightProperties() = default;
        LightProperties(LightType t) : type(t) {}

        void AcceptReflector(IReflector& reflector) override
        {
            reflector.SetMarker("Light");
            reflector.SetReadOnlyFlag(true);
            reflector.VisitEnum("Type", R_CAST<int&>(type), {
                "Point",
                "Directional",
                "Unknown",
            });
            reflector.SetReadOnlyFlag(false);
            reflector.VisitBool("Can Cast Shadows", canCastShadows);
            reflector.VisitColor3("Color",  color);
            reflector.VisitFloat("Diffuse Intensity", diffuseIntensity);
            reflector.VisitFloat("Specular Intensity", specularIntensity);
            reflector.VisitFloat("Cutoff", cutoffRange);
        }

        VariantData Serialize() const override
        {
            auto data = Base::Serialize();
            data["type"] = INT_CAST(type);
            data["color"] = color;
            data["diffuseIntensity"] = diffuseIntensity;
            data["specularIntensity"] = specularIntensity;
            data["cutoffRange"] = cutoffRange;
            data["canCastShadows"] = canCastShadows;
            return data;
        }

        MAYBE_UNUSED bool Deserialize(const VariantData& data) override
        {
            if (!Base::Deserialize(data)) return false;
            type = CAST<LightType>(data["type"].GetInt());
            color = CAST<Color3F>(data["color"].GetVec3());
            diffuseIntensity = data["diffuseIntensity"].GetFloat();
            specularIntensity = data["specularIntensity"].GetFloat();
            cutoffRange = data["cutoffRange"].GetFloat();
            if (data.HasKey("canCastShadows")) canCastShadows = data["canCastShadows"].GetBool();
            return true;
        }

        LightType type = LightType::None;
        Color3F color {};
        float diffuseIntensity = 1.f;
        float specularIntensity = 1.f;
        float cutoffRange = 500.0f;
        //! Enables shadow casting for supported directional and point lights.
        bool canCastShadows = true;

        Color3F DiffuseColor()
        {
            return CAST<Color3F>(color * diffuseIntensity);
        }

        Color3F SpecularColor()
        {
            return CAST<Color3F>(color * specularIntensity);
        }
    };

    struct DirectLightComponent : public IComponent
    {
        IMPLEMENT_COMPONENT(DirectLightComponent);

        void AcceptReflector(IReflector& reflector) override
        {
            reflector.SetMarker("Light");
            reflector.VisitBool("Can Cast Shadows", properties.canCastShadows);
            reflector.VisitColor3("Color",  properties.color);
            reflector.VisitFloat("Diffuse Intensity", properties.diffuseIntensity);
            reflector.VisitFloat("Specular Intensity", properties.specularIntensity);
            reflector.VisitVec3("Direction", direction);
        }

        VariantData Serialize() const override
        {
            auto data = Base::Serialize();
            data["properties"] = properties.Serialize();
            data["direction"] = direction;
            return data;
        }

        MAYBE_UNUSED bool Deserialize(const VariantData& data) override
        {
            if (!Base::Deserialize(data)) return false;
            direction = data["direction"].GetVec3();
            properties.Deserialize(data["properties"]);
            return true;
        }

        LightProperties properties { LightType::Point };
        glm::vec3 direction;
    };

    struct PointLightComponent : public IComponent
    {
        IMPLEMENT_COMPONENT(PointLightComponent);

        void AcceptReflector(IReflector& reflector) override
        {
            properties.AcceptReflector(reflector);

            reflector.SetMarker("Light");
            reflector.VisitFloat("Constant", constant);
            reflector.VisitFloat("Linear",  linear);
            reflector.VisitFloat("Quadratic",  quadratic);
        }

        VariantData Serialize() const override
        {
            
            auto data = Base::Serialize();
            data["properties"] = properties.Serialize();
            data["constant"] = constant;
            data["linear"] = linear;
            data["quadratic"] = quadratic;
            return data;
        }

        MAYBE_UNUSED bool Deserialize(const VariantData& data) override
        {
            if (!Base::Deserialize(data)) return false;
            constant = data["constant"].GetFloat();
            linear = data["linear"].GetFloat();
            quadratic = data["quadratic"].GetFloat();
            properties.Deserialize(data["properties"]);
            return true;
        }


        LightProperties properties { LightType::Directional };
        float constant = 1.0f;
        float linear = 0.1f;
        float quadratic = 0.05f;
    };
}
