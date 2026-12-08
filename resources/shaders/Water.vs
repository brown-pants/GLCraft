#version 330 core

layout (location = 0) in vec3 pos;
layout (location = 1) in vec2 texCoord;
layout (location = 2) in mat4 instance_matrix;

out vec2 tileUV;
out float visibility;
uniform mat4 view;
uniform mat4 projection;

void main()
{
    vec4 cameraPos = view * instance_matrix * vec4(pos, 1.0);
    visibility = exp(-pow(length(cameraPos.xyz) * 0.005, 9.5));
    tileUV = texCoord * vec2(length(instance_matrix[0].xyz), length(instance_matrix[1].xyz));
    gl_Position = projection * cameraPos;
}
