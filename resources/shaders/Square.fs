#version 330 core

in vec2 tileUV;
flat in float material;
flat in vec3 normal;
in float visibility;
in vec4 fragPosLightSpace;
out vec4 FragColor;
uniform sampler2D tex;
uniform int tex2d_count;
uniform sampler2D shadowMap;
uniform int shadowQuality;
uniform vec3 sunDir;
uniform vec3 skyColor;
uniform vec3 diveColor;

float shadowAmount(float diffuse)
{
    vec3 p = fragPosLightSpace.xyz / fragPosLightSpace.w * 0.5 + 0.5;
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0)))) return 0.0;
    float bias = mix(0.0025, 0.0008, diffuse);
    if (shadowQuality == 1) return p.z - bias > texture(shadowMap, p.xy).r ? 1.0 : 0.0;
    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
    float shadow = 0.0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            shadow += p.z - bias > texture(shadowMap, p.xy + vec2(x, y) * texel).r ? 1.0 : 0.0;
    return shadow / 9.0;
}

void main()
{
    vec2 uv = clamp(fract(tileUV), vec2(0.03125), vec2(0.96875));
    uv.y = (uv.y + material) / float(tex2d_count);
    vec4 rgba = texture(tex, uv);
    if (rgba.a < 0.5) discard;

    bool day = sunDir.y >= 0.0;
    vec3 lightDir = day ? sunDir : -sunDir;
    float diffuse = max(dot(normal, lightDir), 0.0);
    float shadow = shadowQuality != 0 && diffuse > 0.0 ? shadowAmount(diffuse) : 0.0;
    float light = 0.3 + (1.0 - shadow) * diffuse * (day ? 0.8 : 0.2);
    FragColor = mix(vec4(skyColor, 1.0), vec4(light * rgba.rgb * diveColor, 1.0), visibility);
}
