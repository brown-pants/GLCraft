#version 330 core

layout (location = 0) in vec3 pos;
layout (location = 1) in vec2 texCoord;
layout (location = 2) in float instance_vOffset;
layout (location = 3) in mat4 instance_matrix;

out vec2 tileUV;
flat out float material;
flat out vec3 normal;
out float visibility;
out vec4 fragPosLightSpace;
uniform mat4 view;
uniform mat4 projection;
uniform float density;
uniform float gradient;
uniform mat4 lightSpaceMatrix;

void main()
{
    vec4 worldPos = instance_matrix * vec4(pos, 1.0);
    vec4 cameraPos = view * worldPos;
    normal = -instance_matrix[2].xyz;
    fragPosLightSpace = lightSpaceMatrix * worldPos;
    visibility = exp(-pow(length(cameraPos.xyz) * density, gradient));
    tileUV = texCoord * vec2(length(instance_matrix[0].xyz), length(instance_matrix[1].xyz));
    material = instance_vOffset;
    gl_Position = projection * cameraPos;
}
