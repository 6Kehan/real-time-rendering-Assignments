#version 330 core
out vec4 FragColor;

in vec3 Normal;
in vec3 Position;

uniform vec3 cameraPos;
uniform sampler2D skyboxMap;

// 1: Reflection, 2: Refraction, 3: Fresnel Mix, 4: Dispersion
uniform int mode; 

uniform float uIOR;           // 基础折射率
uniform float uFresnelPower;  // 菲涅尔强度

uniform vec3 uDispersionRGB;  // x=Red, y=Green, z=Blue

const vec2 invAtan = vec2(0.1591, 0.3183);

vec2 SampleSphericalMap(vec3 v)
{
    vec2 uv = vec2(atan(v.z, v.x), asin(v.y));
    uv *= invAtan;
    uv += 0.5;
    return uv;
}

float fresnelSchlick(float cosTheta, float F0)
{
    return F0 + (1.0 - F0) * pow(1.0 - cosTheta, uFresnelPower);
}

void main()
{
    vec3 I = normalize(Position - cameraPos);
    vec3 N = normalize(Normal);
    
    // 基础折射比
    float ratio = 1.0 / uIOR; 
    
    // 计算菲涅尔
    float F0 = abs((1.0 - uIOR) / (1.0 + uIOR));
    F0 = F0 * F0;
    float cosTheta = dot(-I, N);
    cosTheta = clamp(cosTheta, 0.0, 1.0);
    float F = fresnelSchlick(cosTheta, F0);

    vec3 finalColor;

    if (mode == 1) { 
        // Reflection
        vec3 R = reflect(I, N);
        finalColor = texture(skyboxMap, SampleSphericalMap(normalize(R))).rgb;
    } 
    else if (mode == 2) { 
        // Refraction
        vec3 R = refract(I, N, ratio);
        finalColor = texture(skyboxMap, SampleSphericalMap(normalize(R))).rgb;
    }
    else if (mode == 3) { 
        // Fresnel Mix
        vec3 R_reflect = reflect(I, N);
        vec3 R_refract = refract(I, N, ratio);
        vec3 c_reflect = texture(skyboxMap, SampleSphericalMap(normalize(R_reflect))).rgb;
        vec3 c_refract = texture(skyboxMap, SampleSphericalMap(normalize(R_refract))).rgb;
        finalColor = mix(c_refract, c_reflect, F);
    }
    else { 

        // 分别计算 R、G、B 的折射比
        // 在基础 ratio 上加上不同的偏移量
        float ratioR = ratio * (1.0 - uDispersionRGB.x); // Red
        float ratioG = ratio * (1.0 - uDispersionRGB.y); // Green (通常接近原值)
        float ratioB = ratio * (1.0 + uDispersionRGB.z); // Blue
        
        vec3 R_r = refract(I, N, ratioR);
        vec3 R_g = refract(I, N, ratioG);
        vec3 R_b = refract(I, N, ratioB);
        
        float cR = texture(skyboxMap, SampleSphericalMap(normalize(R_r))).r;
        float cG = texture(skyboxMap, SampleSphericalMap(normalize(R_g))).g;
        float cB = texture(skyboxMap, SampleSphericalMap(normalize(R_b))).b;
        
        vec3 color_dispersed = vec3(cR, cG, cB);
        
        // 反射层
        vec3 R_reflect = reflect(I, N);
        vec3 color_reflect = texture(skyboxMap, SampleSphericalMap(normalize(R_reflect))).rgb;
        
        finalColor = mix(color_dispersed, color_reflect, F);
    }
    
    // Tone Mapping
    finalColor = finalColor / (finalColor + vec3(1.0));
    finalColor = pow(finalColor, vec3(1.0/2.2));
    
    FragColor = vec4(finalColor, 1.0);
}