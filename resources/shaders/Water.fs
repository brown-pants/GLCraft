#version 330 core

in vec2 tileUV;
in float visibility;
out vec4 FragColor;
uniform sampler2D tex;
uniform vec3 sunDir;
uniform vec3 skyColor;
uniform int frameIndex;
uniform int frameCount;

void main()
{
    vec2 uv = clamp(fract(tileUV), vec2(0.03125), vec2(0.96875));
    uv.y = (uv.y + float(frameIndex)) / float(frameCount);
    vec4 rgba = texture(tex, uv) * vec4(0.3, 0.5, 0.7, 1.0);
    float light = 0.3 + abs(sunDir.y) * (sunDir.y > 0.0 ? 0.8 : 0.2);
    FragColor = mix(vec4(skyColor, 1.0), vec4(light * rgba.rgb, rgba.a), visibility);
}
