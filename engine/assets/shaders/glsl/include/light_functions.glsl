@include "material.glsl"
@include "light_types.glsl"
@include "shadow_functions.glsl"

/**
 * @brief Calculates the ambient light contribution.
 * @return The ambient light color.
 */
vec3 CalcAmbientLightWithAO(Material material, vec3 ambientLight, sampler2D occlusionMap, vec2 texCoord0, float aoFactor)
{
    float ao = texture(occlusionMap, texCoord0).r;
    ao = max(0.1, mix(1.0, ao, aoFactor));
    return ambientLight * material.ambient * ao;
}

/**
 * @brief Calculates the ambient light contribution.
 * @param material The material properties.
 * @param ambientLight The ambient light color.
 * @return The ambient light color.
 */
vec3 CalcAmbientLight(Material material, vec3 ambientLight)
{
    return ambientLight * material.ambient;
}
/**
 * @brief Calculates the specular color contribution.
 * @param material The material properties.
 * @param specularColor The specular color.
 * @param lightDir The light direction.
 * @param normal The normal vector.
 * @param viewDir The view direction.
 * @return The specular color.
 */
vec3 CalcSpecularColor(Material material, vec3 specularColor, vec3 lightDir, vec3 normal, vec3 viewDir)
{
    // 1. Calculate the Halfway Vector (Blinn-Phong)
    vec3 halfwayDir = normalize(lightDir + viewDir);

    // 2. Calculate the Specular Factor
    float spec = pow(max(dot(normal, halfwayDir), 0.0), material.shininess);

    // 3. Combine with Material properties and Light color
    return max(vec3(0.0), specularColor * material.specular * spec);
}

/**
 * @brief Calculates the direct light contribution.
 * @param material The material properties.
 * @param light The direct light.
 * @param normal The normal vector.
 * @param viewDir The view direction.
 * @return The direct light contribution.
 */
vec3 CalcDirectLight(Material material, DirectLight light, vec3 normal, vec3 viewDir)
{
    // Ensure the direction is normalized (Incase CPU normalization failed)
    vec3 lightDir = normalize(-light.direction);

    float dotNL = dot(normal, lightDir);
    float diff = max(dotNL, 0.0);

    vec3 diffuseLight = light.properties.color * light.properties.diffuseIntensity;
    vec3 diffuse = diffuseLight * material.diffuse * diff;
    // Specular color
    vec3 specularLight = light.properties.color * light.properties.specularIntensity;
    vec3 specular = CalcSpecularColor(material, specularLight, lightDir, normal, viewDir);

    return max(vec3(0.0), diffuse + specular);
}

/**
 * @brief Calculates the point light contribution.
 * @param material The material properties.
 * @param light The point light.
 * @param fragPos The fragment position.
 * @param normal The normal vector.
 * @param viewDir The view direction.
 * @return The point light contribution.
 */
vec3 CalcPointLight(Material material, PointLight light, vec3 fragPos, vec3 normal, vec3 viewDir)
{
    vec3 lightDir = light.position - fragPos;
    float dist = length(lightDir);
    
    // Smooth windowing
    float window = clamp(1.0 - pow(dist / light.cutoff, 4.0), 0.0, 1.0);
    window = window * window;

    float attenuation = window / (light.constant + (light.linear * dist) + (light.quadratic * dist * dist));

    // INSTEAD OF RETURN: Use attenuation to multiply everything
    // If attenuation is 0, the whole result becomes 0, which is safe to add in main.
    
    lightDir = normalize(lightDir);
    float diff = max(dot(normal, lightDir), 0.0);
    
    vec3 diffuse = light.properties.color * light.properties.diffuseIntensity * diff;

    // Specular color
    vec3 specularLight = light.properties.color * light.properties.specularIntensity;
    vec3 specular = CalcSpecularColor(material, specularLight, lightDir, normal, viewDir);


    return (diffuse + specular) * attenuation;
}

/*
 * @brief Accumulates all lighting contributions.
 * @param fragPos The fragment position.
 * @param normal The normal vector.
 * @param viewDir The view direction.
 * @return The accumulated lighting.
 */
// GLSL uses global uniforms directly or passes fixed-size arrays
vec3 AccumulateLighting(
    Material material,
    vec3 fragPos,
    vec3 normal,
    vec3 viewDir,
    vec4 lightSpacePosition)
{
    vec3 result = vec3(0.0);

    // 1. Accumulate Directional Lights
    // Accessing the global uniform _DirectLights and _NumDirectLight
    for (int i = 0; i < _NumDirectLight; ++i) 
    {
        float shadow = material.receiveShadows > 0.0 && i == _ShadowLightIndex
            ? CalcShadow(lightSpacePosition, normal, normalize(-_DirectLights[i].direction))
            : 0.0;
        result += CalcDirectLight(material, _DirectLights[i], normal, viewDir) * (1.0 - shadow);
    }

    // 2. Accumulate Point Lights
    // Accessing the global uniform _PointLights and _NumPointLight
    for (int i = 0; i < _NumPointLight; ++i) 
    {
        vec3 pointLightContribution = CalcPointLight(material, _PointLights[i], fragPos, normal, viewDir);
        vec3 toLight = _PointLights[i].position - fragPos;
        float shadow = material.receiveShadows > 0.0
            ? CalcPointShadow(i, fragPos, normal, normalize(toLight))
            : 0.0;
        result += pointLightContribution * (1.0 - shadow);
    }

    return result;
}

const float PI = 3.14159265359;

float DistributionGGX(float nDotH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float denominator = nDotH * nDotH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denominator * denominator, 0.0001);
}

float GeometrySchlickGGX(float nDotV, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return nDotV / max(nDotV * (1.0 - k) + k, 0.0001);
}

float GeometrySmith(float nDotV, float nDotL, float roughness)
{
    return GeometrySchlickGGX(nDotV, roughness) * GeometrySchlickGGX(nDotL, roughness);
}

vec3 FresnelSchlick(float cosTheta, vec3 f0)
{
    return f0 + (1.0 - f0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 EvaluateLight(
    vec3 diffuseRadiance,
    vec3 specularRadiance,
    vec3 normal,
    vec3 viewDir,
    vec3 lightDir,
    vec3 albedo,
    float metalness,
    float roughness,
    vec3 specularColor,
    bool hasSpecularMap)
{
    vec3 halfVector = normalize(viewDir + lightDir);
    float nDotL = max(dot(normal, lightDir), 0.0);
    float nDotV = max(dot(normal, viewDir), 0.0);
    float nDotH = max(dot(normal, halfVector), 0.0);
    float hDotV = max(dot(halfVector, viewDir), 0.0);

    vec3 f0 = mix(vec3(0.04), albedo, metalness);
    if (hasSpecularMap)
    {
        f0 = mix(specularColor, albedo, metalness);
    }
    vec3 fresnel = FresnelSchlick(hDotV, f0);
    float distribution = DistributionGGX(nDotH, roughness);
    float geometry = GeometrySmith(nDotV, nDotL, roughness);
    vec3 specular = distribution * geometry * fresnel /
        max(4.0 * nDotV * nDotL, 0.0001);

    vec3 diffuseWeight = (vec3(1.0) - fresnel) * (1.0 - metalness);
    vec3 diffuse = diffuseWeight * albedo / PI;
    return (diffuse * diffuseRadiance + specular * specularRadiance) * nDotL;
}

vec3 AccumulatePBRLighting(
    Material material,
    vec3 fragPos,
    vec3 normal,
    vec3 viewDir,
    vec4 lightSpacePosition,
    vec3 albedo,
    float metalness,
    float roughness,
    vec3 specularColor,
    bool hasSpecularMap)
{
    vec3 result = vec3(0.0);

    for (int i = 0; i < _NumDirectLight; ++i)
    {
        vec3 lightDir = normalize(-_DirectLights[i].direction);
        float shadow = material.receiveShadows * _DirectLights[i].properties.castShadow *
            CalcShadow(lightSpacePosition, normal, lightDir);
        vec3 diffuseRadiance = _DirectLights[i].properties.color *
            _DirectLights[i].properties.diffuseIntensity;
        vec3 specularRadiance = _DirectLights[i].properties.color *
            _DirectLights[i].properties.specularIntensity;
        result += EvaluateLight(diffuseRadiance, specularRadiance, normal, viewDir, lightDir,
            albedo, metalness, roughness, specularColor, hasSpecularMap) * (1.0 - shadow);
    }

    for (int i = 0; i < _NumPointLight; ++i)
    {
        vec3 lightOffset = _PointLights[i].position - fragPos;
        float distanceToLight = length(lightOffset);
        vec3 lightDir = normalize(lightOffset);
        float window = clamp(1.0 - pow(distanceToLight / _PointLights[i].cutoff, 4.0), 0.0, 1.0);
        window *= window;
        float attenuation = window / (
            _PointLights[i].constant +
            _PointLights[i].linear * distanceToLight +
            _PointLights[i].quadratic * distanceToLight * distanceToLight);
        vec3 diffuseRadiance = _PointLights[i].properties.color * attenuation *
            _PointLights[i].properties.diffuseIntensity;
        vec3 specularRadiance = _PointLights[i].properties.color * attenuation *
            _PointLights[i].properties.specularIntensity;
        float shadow = material.receiveShadows * _PointLights[i].properties.castShadow *
            CalcPointShadow(i, fragPos, normal, lightDir);
        result += EvaluateLight(diffuseRadiance, specularRadiance, normal, viewDir, lightDir,
            albedo, metalness, roughness, specularColor, hasSpecularMap) * (1.0 - shadow);
    }

    return result;
}