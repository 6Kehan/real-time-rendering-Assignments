#version 330 core
out vec4 FragColor;

in vec3 localPos;

uniform sampler2D skyboxMap;

const vec2 invAtan = vec2(0.1591, 0.3183);

vec2 SampleSphericalMap(vec3 v)
{
    vec2 uv = vec2(atan(v.z, v.x), asin(v.y));
    uv *= invAtan;
    uv += 0.5;
    return uv;
}

void main()
{
    vec2 uv = SampleSphericalMap(normalize(localPos)); 
    vec3 color = texture(skyboxMap, uv).rgb;
    
    // Tone Mapping
    // 将高动态范围压缩到 [0, 1]
    color = color / (color + vec3(1.0));
    
    // Gamma
    color = pow(color, vec3(1.0/2.2)); 
    
    FragColor = vec4(color, 1.0);
}