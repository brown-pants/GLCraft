#version 330 core

layout (location = 0) in vec3 pos;
layout (location = 1) in vec2 texCoord;
layout (location = 2) in float instance_vOffset;
layout (location = 3) in mat4 instance_matrix;

out vec2 tileUV;
flat out float material;
uniform mat4 lightSpaceMatrix;

void main()
{
    tileUV = texCoord * vec2(length(instance_matrix[0].xyz), length(instance_matrix[1].xyz));
    material = instance_vOffset;
    gl_Position = lightSpaceMatrix * instance_matrix * vec4(pos, 1.0);
}
