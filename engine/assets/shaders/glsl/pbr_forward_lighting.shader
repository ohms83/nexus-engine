@glsl_version 330 core

@program vertex
@include "include/common.glsl"

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 4) in vec3 aTangent;
layout (location = 6) in vec2 aTexCoord0;

invariant gl_Position;
out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoord0;
out mat3 TBN;
out vec4 FragPosLightSpace;

uniform mat4 _Model;
uniform mat4 _View;
uniform mat4 _Projection;
uniform mat4 _LightSpaceMatrix;

void main()
{
    vec4 worldPos = _Model * vec4(aPos, 1.0);
    FragPos = vec3(worldPos);
    FragPosLightSpace = _LightSpaceMatrix * worldPos;
    Normal = TransformNormalToWorldSpace(aNormal, _Model);
    TexCoord0 = aTexCoord0;
    TBN = GetTBNMatrix(aTangent, aNormal, mat3(_Model));

    gl_Position = _Projection * _View * worldPos;
}
@endprogram vertex

@program fragment
@include "include/color.glsl"
@include "include/material.glsl"
@include "include/light_types.glsl"

out vec4 FragColor;

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord0;
in mat3 TBN;
in vec4 FragPosLightSpace;

uniform vec3 _CameraPos;
uniform sampler2D _DiffuseMap;
uniform sampler2D _NormalMap;
uniform sampler2D _SpecularMap;
uniform sampler2D _MetalnessMap;
uniform sampler2D _RoughnessMap;
uniform sampler2D _MraMap;
uniform sampler2D _OcclusionMap;
uniform sampler2D _EmissiveMap;
uniform int _HasDiffuseMap;
uniform int _HasNormalMap;
uniform int _HasSpecularMap;
uniform int _HasMetalnessMap;
uniform int _HasRoughnessMap;
uniform int _HasMraMap;
uniform int _HasOcclusionMap;
uniform int _HasEmissiveMap;
uniform Material _Material;
uniform vec3 _AmbientLight;
uniform int _NumDirectLight;
uniform DirectLight _DirectLights[8];
uniform int _NumPointLight;
uniform PointLight _PointLights[20];

@include "include/shadow_functions.glsl"
@include "include/light_functions.glsl"

void main()
{
    vec4 baseColor = vec4(_Material.diffuse, 1.0);
    if (_HasDiffuseMap != 0)
    {
        baseColor *= texture(_DiffuseMap, TexCoord0);
    }

    vec3 normal = normalize(Normal);
    if (_HasNormalMap != 0)
    {
        vec3 tangentNormal = texture(_NormalMap, TexCoord0).rgb * 2.0 - 1.0;
        normal = normalize(TBN * tangentNormal);
    }

    float metalness = _Material.metalness;
    if (_HasMetalnessMap != 0)
    {
        metalness = texture(_MetalnessMap, TexCoord0).r;
    }
    metalness = clamp(metalness, 0.0, 1.0);

    float roughness = _Material.roughness;
    if (_HasRoughnessMap != 0)
    {
        roughness = texture(_RoughnessMap, TexCoord0).r;
    }

    float occlusion = _HasOcclusionMap != 0
        ? texture(_OcclusionMap, TexCoord0).r
        : 1.0;
    if (_HasMraMap != 0)
    {
        vec3 mra = texture(_MraMap, TexCoord0).rgb;
        metalness = mra.r;
        roughness = mra.g;
        occlusion = mra.b;
    }
    metalness = clamp(metalness, 0.0, 1.0);
    roughness = clamp(roughness, 0.04, 1.0);

    vec3 viewDir = normalize(_CameraPos - FragPos);
    vec3 specularColor = _HasSpecularMap != 0
        ? texture(_SpecularMap, TexCoord0).rgb
        : vec3(0.04);
    vec3 color = _AmbientLight * baseColor.rgb * (1.0 - metalness) * occlusion +
        AccumulatePBRLighting(
            _Material,
            FragPos,
            normal,
            viewDir,
            FragPosLightSpace,
            baseColor.rgb,
            metalness,
            roughness,
            specularColor,
            _HasSpecularMap != 0);

    vec3 emissive = _Material.emissive;
    if (_HasEmissiveMap != 0)
    {
        emissive *= texture(_EmissiveMap, TexCoord0).rgb;
    }
    color += emissive;

    FragColor = vec4(OutputColor(color), baseColor.a);
}
@endprogram fragment
