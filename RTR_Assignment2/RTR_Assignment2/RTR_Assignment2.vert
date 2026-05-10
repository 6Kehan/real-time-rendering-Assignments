#version 330 core
layout (location = 0) in vec3 aPos;

out vec3 localPos;

uniform mat4 projection;
uniform mat4 view;

void main()
{
    localPos = aPos;
    
    // 移除位移部分，让天空盒永远跟着摄像机
    mat4 rotView = mat4(mat3(view)); 
    vec4 clipPos = projection * rotView * vec4(localPos, 1.0);

    // 强制深度为 1.0
    gl_Position = clipPos.xyww;
}