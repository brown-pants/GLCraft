#version 330 core

in vec2 tileUV;
flat in float material;
uniform sampler2D tex;
uniform int tex2d_count;

void main()
{
    // Leaves are the only alpha-cutout block material.
    if (material == 9.0)
    {
        vec2 uv = clamp(fract(tileUV), vec2(0.03125), vec2(0.96875));
        uv.y = (uv.y + material) / float(tex2d_count);
        if (texture(tex, uv).a < 0.5) discard;
    }
}
