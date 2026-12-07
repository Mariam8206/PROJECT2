#version 430 core
// Lab 5 (6_multiple_lights) Phong shader: 1 directional + NR_POINT_LIGHTS point + 1 spot light.
// Changes from the lab: samplers are named the way mesh.h binds them (texture_diffuse1 / texture_specular1),
// a per-material colour/opacity multiplies the diffuse map, and back faces flip their normal.
out vec4 FragColor;

struct Material {
    sampler2D texture_diffuse1;  // white 1x1 fallback when the mesh has no diffuse map
    sampler2D texture_specular1; // grey 1x1 fallback when the mesh has no specular map
    float shininess;
    vec4 color;                  // Assimp diffuse colour + opacity (glTF baseColorFactor)
};

struct DirLight {
    vec3 direction;
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
};

struct PointLight {
    vec3 position;
    float constant;
    float linear;
    float quadratic;
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
};

struct SpotLight {
    vec3 position;
    vec3 direction;
    float cutOff;
    float outerCutOff;
    float constant;
    float linear;
    float quadratic;
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
};

#define NR_POINT_LIGHTS 4

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoords;

uniform vec3 viewPos;
uniform DirLight dirLight;
uniform PointLight pointLights[NR_POINT_LIGHTS];
uniform SpotLight spotLight;
uniform Material material;

vec4 albedo;   // sampled once per fragment, shared by all light functions
vec3 specMap;

vec3 CalcDirLight(DirLight light, vec3 normal, vec3 viewDir);
vec3 CalcPointLight(PointLight light, vec3 normal, vec3 fragPos, vec3 viewDir);
vec3 CalcSpotLight(SpotLight light, vec3 normal, vec3 fragPos, vec3 viewDir);

void main()
{
    albedo = texture(material.texture_diffuse1, TexCoords) * material.color;
    specMap = vec3(texture(material.texture_specular1, TexCoords));

    vec3 norm = normalize(Normal);
    if (!gl_FrontFacing) norm = -norm; // double-sided meshes (e.g. clock glass) light their back face too
    vec3 viewDir = normalize(viewPos - FragPos);

    vec3 result = CalcDirLight(dirLight, norm, viewDir);
    for (int i = 0; i < NR_POINT_LIGHTS; i++)
        result += CalcPointLight(pointLights[i], norm, FragPos, viewDir);
    result += CalcSpotLight(spotLight, norm, FragPos, viewDir);

    FragColor = vec4(result, albedo.a);
}

vec3 CalcDirLight(DirLight light, vec3 normal, vec3 viewDir)
{
    vec3 lightDir = normalize(-light.direction);
    float diff = max(dot(normal, lightDir), 0.0);
    vec3 reflectDir = reflect(-lightDir, normal);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), material.shininess);
    vec3 ambient = light.ambient * albedo.rgb;
    vec3 diffuse = light.diffuse * diff * albedo.rgb;
    vec3 specular = light.specular * spec * specMap;
    return ambient + diffuse + specular;
}

vec3 CalcPointLight(PointLight light, vec3 normal, vec3 fragPos, vec3 viewDir)
{
    vec3 lightDir = normalize(light.position - fragPos);
    float diff = max(dot(normal, lightDir), 0.0);
    vec3 reflectDir = reflect(-lightDir, normal);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), material.shininess);
    float distance = length(light.position - fragPos);
    float attenuation = 1.0 / (light.constant + light.linear * distance + light.quadratic * (distance * distance));
    vec3 ambient = light.ambient * albedo.rgb;
    vec3 diffuse = light.diffuse * diff * albedo.rgb;
    vec3 specular = light.specular * spec * specMap;
    return (ambient + diffuse + specular) * attenuation;
}

vec3 CalcSpotLight(SpotLight light, vec3 normal, vec3 fragPos, vec3 viewDir)
{
    vec3 lightDir = normalize(light.position - fragPos);
    float diff = max(dot(normal, lightDir), 0.0);
    vec3 reflectDir = reflect(-lightDir, normal);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), material.shininess);
    float distance = length(light.position - fragPos);
    float attenuation = 1.0 / (light.constant + light.linear * distance + light.quadratic * (distance * distance));
    float theta = dot(lightDir, normalize(-light.direction));
    float epsilon = light.cutOff - light.outerCutOff;
    float intensity = clamp((theta - light.outerCutOff) / epsilon, 0.0, 1.0); // soft edge (Lab 5 ch.5)
    vec3 ambient = light.ambient * albedo.rgb;
    vec3 diffuse = light.diffuse * diff * albedo.rgb;
    vec3 specular = light.specular * spec * specMap;
    return (ambient + diffuse + specular) * attenuation * intensity;
}
