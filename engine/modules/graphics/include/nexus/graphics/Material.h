//
// Created by nutta on 7/12/2025.
//
#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/Array.h"

#include "Texture.h"
#include "GraphicsConst.h"
#include "Shader.h"
#include "RenderingInterface.h"

#include "nexus/reflection/Reflection.h"
#include "nexus/resource/Resource.h"
#include "nexus/core/Color.h"

NXS_NAMESPACE
{
    class ResourceManager;

    //! A list of enumerations representing commonly used texture types.
    enum class TextureType
    {
        //! @brief Undefined texture type.
        Undefined,
        //! @brief Diffuse color map (albedo).
        Diffuse,
        //! @brief Normal map, used for surface detail.
        Normal,
        //! @brief Depth map (height map).
        Depth,
        //! @brief Specular highlight map.
        Specular,
        //! @brief Emissive map, for self-illuminating surfaces.
        Emissive,
        /**
         * @brief Ambient Occlusion (AO) map.
         * While conventionally named "ambient map" (`map_Ka` in OBJ/MTL), its purpose
         * in modern pipelines is to store pre-calculated ambient light occlusion.
         */
        Ambient,
        //! @brief Opacity map, used for transparency/translucency.
        Opacity,
        //! @brief Metallic map, used in PBR workflows.
        Metalness,
        //! @brief Roughness map, used in PBR workflows.
        Roughness,
        //! @brief Light map, for pre-baked global illumination.
        LightMap,
        //! @brief Packed metallic (R), roughness (G), and ambient occlusion (B) map.
        MetalnessRoughnessOcclusion,
    };

    enum class MaterialShadingModel
    {
        BlinnPhong,
        MetallicRoughness,
    };

    inline std::string TextureTypeToString(TextureType type)
    {
        switch(type)
        {
            case TextureType::Diffuse: return "Diffuse";
            case TextureType::Normal: return "Normal";
            case TextureType::Depth: return "Depth";
            case TextureType::Specular: return "Specular";
            case TextureType::Emissive: return "Emissive";
            case TextureType::Ambient: return "Ambient";
            case TextureType::Opacity: return "Opacity";
            case TextureType::Metalness: return "Metalness";
            case TextureType::Roughness: return "Roughness";
            case TextureType::LightMap: return "LightMap";
            case TextureType::MetalnessRoughnessOcclusion: return "MRA";
            case TextureType::Undefined: return "Undefined";
            default: return "Undefined";
        }
    }

    inline std::string ShadingModelToString(MaterialShadingModel model)
    {
        switch(model)
        {
            case MaterialShadingModel::BlinnPhong: return "BlinnPhong";
            case MaterialShadingModel::MetallicRoughness: return "MetallicRoughness";
            default: return "Unknown";
        }
    }

    class Material final : public Resource, public IReflectable
    {
        IMPLEMENT_REFLECTION(Material, IReflectable)
    public:
        explicit Material(std::string path, uint32_t resourceId);

        struct TextureInfo
        {
            Ref<Texture> texture;
            TextureType type;
            std::string uniformName;
            std::string path;
        };

        MaterialShadingModel shadingModel = MaterialShadingModel::BlinnPhong;
        Color3F ambient {0.2f, 0.2f, 0.2f};
        Color3F diffuse {0.8f, 0.8f, 0.8f};
        Color3F specular {Color3F::Black};
        Color3F emissive {Color3F::Black};
        float shininess = 0;
        float metalness = 0.0f;
        float roughness = 1.0f;
        bool wireframe = false;
        bool cull = false;
        bool depthTest = false;
        bool depthWrite = false;
        //! Include this mesh in shadow maps, with diffuse and opacity map alpha testing.
        bool castShadow = true;
        //! Apply the directional shadow map when shading this material.
        bool receiveShadows = true;
        BlendMode blendMode = BlendMode::None;
        DepthFunction depthFunction = DepthFunction::Lesser;

        NODISCARD bool IsBlendable() const
        {
            return blendMode != BlendMode::None;
        }

        /**
         * Add the given texture to the texture list.
         * @param texture Texture to add.
         * @param type Texture type.
         * @return Newly added texture's slot, or -1 if the error occured.
         */
        MAYBE_UNUSED int32_t AddTexture(Ref<Texture> texture, TextureType type);
        /**
         * Add the given texture to the texture list.
         * @param texture Texture to add.
         * @param uniform A uniform name of this texture.
         * @return Newly added texture's slot.
         */
        MAYBE_UNUSED int32_t AddTexture(Ref<Texture> texture, std::string uniform);
        NODISCARD Ref<Texture> GetTexture(uint32_t slot) const;
        NODISCARD Ref<Texture> GetTextureOfType(TextureType type) const;

        //! Check whether a texture of the specified type is used in this material.
        NODISCARD bool HasTextureType(TextureType type) const;

        NODISCARD const Array<TextureInfo>& GetAllTextures() const
        {
            return m_textures;
        }

        // Accessors for texture metadata
        NODISCARD std::string GetTexturePath(uint32_t slot) const;
        NODISCARD std::string GetTextureUniform(uint32_t slot) const;
        NODISCARD TextureType GetTextureType(uint32_t slot) const;

        void SetShader(Ref<Shader> shader);
        NODISCARD Ref<Shader> GetShader() const
        {
            return m_shader;
        }

        NODISCARD Ref<GpuProgram> GetGpuProgram() const
        {
            return m_shader ? m_shader->GetGpuProgram() : nullptr;
        }

        //! Create a default shader based on the material properties.
        void CreateDefaultShader(ResourceManager& resourceManager);

        NODISCARD size_t TextureCount() const { return m_textures.size(); }

        void AcceptReflector(IReflector& r) override;

        // Serialization
        NODISCARD VariantData Serialize() const override;
        MAYBE_UNUSED bool Deserialize(const VariantData& data) override;

        MAYBE_UNUSED Ref<GpuProgram> Use();

        void Resolve(class ResourceManager& resourceManager);

    private:
        Ref<Shader> m_shader;
        std::string m_shaderPath;

        Array<TextureInfo> m_textures;
    };
}
