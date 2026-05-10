#version 330 core
out vec4 FragColor;

in vec3 Normal;
in vec3 Position;

uniform vec3 cameraPos;
uniform sampler2D skyboxMap;

const vec2 invAtan = vec2(0.1591, 0.3183);

// 把 3D 反射向量转成 2D UV 坐标
{
    vec2 uv = vec2(atan(v.z, v.x), asin(v.y));
    uv *= invAtan;
    uv += 0.5;
    return uv;
}

void main()
{
    // 计算入射向量
    vec3 I = normalize(Position - cameraPos);
    
    // 计算反射向量 
    vec3 R = reflect(I, normalize(Normal));
    
    // 采样天空盒
    vec2 uv = SampleSphericalMap(normalize(R));
    vec3 color = texture(skyboxMap, uv).rgb;
    
    // Tone Mapping & Gamma
    color = color / (color + vec3(1.0));
    color = pow(color, vec3(1.0/2.2));
    
    FragColor = vec4(color, 1.0);
}