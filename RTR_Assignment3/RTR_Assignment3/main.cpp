#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <iostream>
#include <vector>
#include <string>

#pragma comment(linker, "/SUBSYSTEM:CONSOLE")


const unsigned int SCR_WIDTH = 1920;
const unsigned int SCR_HEIGHT = 1080;

// 相机初始参数
glm::vec3 cameraPos = glm::vec3(0.0f, 0.5f, 3.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);

// 鼠标与视角控制变量
bool firstMouse = true;
float yaw = -90.0f;
float pitch = 0.0f;
float lastX = SCR_WIDTH / 2.0;
float lastY = SCR_HEIGHT / 2.0;
float fov = 45.0f;
bool cameraActive = false; 
// 时间差变量
float deltaTime = 0.0f;
float lastFrame = 0.0f;

//状态控制
enum ModelType { MODEL_LOADED, MODEL_CUBE, MODEL_SPHERE };
ModelType currentModel = MODEL_LOADED;
bool spacePressed = false;

// 材质类型枚举：岩石，金属，木头
enum MaterialType { MAT_DEFAULT, MAT_METAL, MAT_WOOD };
MaterialType currentMaterial = MAT_DEFAULT;
bool tabPressed = false; 

bool rmbPressed = false; 

// 映射模式：0=无效果, 1=Normal, 2=Bump
int mappingMode = 1;

// Bump Strength控制凹凸贴图的深度
float bumpStrength = 10.0f;

// 旋转控制
bool autoRotate = true;  
float objRotation = 0.0f; 

struct Vertex {
    glm::vec3 Position;
    glm::vec3 Normal;
    glm::vec2 TexCoords;
    glm::vec3 Tangent;   // 切线
    glm::vec3 Bitangent; // 副切线
};

// Object Vertex Shader
const char* objectVS = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;
layout (location = 3) in vec3 aTangent;
layout (location = 4) in vec3 aBitangent;

out VS_OUT {
    vec3 FragPos;
    vec2 TexCoords;
    mat3 TBN; 
} vs_out;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

void main() {
    vs_out.FragPos = vec3(model * vec4(aPos, 1.0));
    vs_out.TexCoords = aTexCoords;

    // 构建 TBN 矩阵，用于将切线空间的法线转换到世界空间
    mat3 normalMatrix = transpose(inverse(mat3(model)));
    vec3 T = normalize(normalMatrix * aTangent);
    vec3 N = normalize(normalMatrix * aNormal);
    T = normalize(T - dot(T, N) * N);
    vec3 B = cross(N, T);

    vs_out.TBN = mat3(T, B, N);
    gl_Position = projection * view * model * vec4(aPos, 1.0);
}
)";

// Object Fragment Shader
const char* objectFS = R"(
#version 330 core
out vec4 FragColor;

in VS_OUT {
    vec3 FragPos;
    vec2 TexCoords;
    mat3 TBN;
} fs_in;

uniform sampler2D diffuseMap; // 漫反射贴图
uniform sampler2D normalMap;  // 法线贴图

uniform vec3 lightPos;
uniform vec3 viewPos;
uniform int mappingMode; // 0:None, 1:Normal, 2:Bump
uniform float bumpScale; 

void main() {
    vec3 normal;

    if (mappingMode == 1) { 
        normal = texture(normalMap, fs_in.TexCoords).rgb;
        normal = normal * 2.0 - 1.0;    
        normal = normalize(fs_in.TBN * normal); 
    } 
    else if (mappingMode == 2) {
        //Bump Mapping
        vec3 colorData = texture(diffuseMap, fs_in.TexCoords).rgb;
        // 转换为灰度值
        float height = dot(colorData, vec3(0.299, 0.587, 0.114)); 
        float dHx = dFdx(height);
        float dHy = dFdy(height);
       
        vec3 N = normalize(fs_in.TBN[2]); // 原始几何法线
        vec3 T = normalize(fs_in.TBN[0]); // 切线
        vec3 B = normalize(fs_in.TBN[1]); // 副切线
        // 根据梯度扰动法线
        normal = normalize(N - (dHx * bumpScale * T + dHy * bumpScale * B));
    } 
    else {
        // 0. None
        normal = normalize(fs_in.TBN[2]);
    }

    // 标准 Phong 光照计算
    vec3 color = texture(diffuseMap, fs_in.TexCoords).rgb;
    vec3 ambient = 0.1 * color;

    // Diffuse
    vec3 lightDir = normalize(lightPos - fs_in.FragPos);
    float diff = max(dot(normal, lightDir), 0.0);
    vec3 diffuse = diff * vec3(1.0);

    vec3 viewDir = normalize(viewPos - fs_in.FragPos);
    vec3 halfwayDir = normalize(lightDir + viewDir);  
    float spec = pow(max(dot(normal, halfwayDir), 0.0), 32.0);
    vec3 specular = vec3(0.5) * spec; 

    vec3 result = (ambient + diffuse + specular) * color;
    
    result = result / (result + vec3(1.0));
    result = pow(result, vec3(1.0/2.2));

    FragColor = vec4(result, 1.0);
}
)";

// 天空盒顶点着色器
const char* skyboxVS = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
out vec3 WorldPos;
uniform mat4 projection;
uniform mat4 view;
void main() {
    WorldPos = aPos;
    // 移除视图矩阵的位移部分，使天空盒永远位于相机中心
    mat4 rotView = mat4(mat3(view)); 
    vec4 clipPos = projection * rotView * vec4(WorldPos, 1.0);
    // 确保天空盒深度永远为 1.0
    gl_Position = clipPos.xyww;
}
)";

// 天空盒片段着色器
const char* skyboxFS = R"(
#version 330 core
out vec4 FragColor;
in vec3 WorldPos;
uniform sampler2D equirectangularMap;
const vec2 invAtan = vec2(0.1591, 0.3183);
// 将球面坐标映射到 UV 坐标
vec2 SampleSphericalMap(vec3 v) {
    vec2 uv = vec2(atan(v.z, v.x), asin(v.y));
    uv *= invAtan; uv += 0.5; return uv;
}
void main() {
    vec2 uv = SampleSphericalMap(normalize(WorldPos)); 
    vec3 color = texture(equirectangularMap, uv).rgb;
    // 色调映射
    color = color / (color + vec3(1.0));
    color = pow(color, vec3(1.0/2.2)); 
    FragColor = vec4(color, 1.0);
}
)";

// 生成立方体顶点数据
std::vector<Vertex> GenerateCube() {
    std::vector<Vertex> vertices;
    auto addFace = [&](glm::vec3 n, glm::vec3 t, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3, glm::vec3 p4) {
        glm::vec2 uv1(0.0f, 1.0f), uv2(0.0f, 0.0f), uv3(1.0f, 0.0f), uv4(1.0f, 1.0f);
        vertices.push_back({ p1, n, uv1, t, glm::vec3(0) });
        vertices.push_back({ p2, n, uv2, t, glm::vec3(0) });
        vertices.push_back({ p3, n, uv3, t, glm::vec3(0) });
        vertices.push_back({ p1, n, uv1, t, glm::vec3(0) });
        vertices.push_back({ p3, n, uv3, t, glm::vec3(0) });
        vertices.push_back({ p4, n, uv4, t, glm::vec3(0) });
    };
    addFace({ 0,0,1 }, { 1,0,0 }, { -1,1,1 }, { -1,-1,1 }, { 1,-1,1 }, { 1,1,1 }); // Front
    addFace({ 0,0,-1 }, { -1,0,0 }, { 1,1,-1 }, { 1,-1,-1 }, { -1,-1,-1 }, { -1,1,-1 }); // Back
    addFace({ 0,1,0 }, { 1,0,0 }, { -1,1,-1 }, { -1,1,1 }, { 1,1,1 }, { 1,1,-1 }); // Top
    addFace({ 0,-1,0 }, { 1,0,0 }, { -1,-1,1 }, { -1,-1,-1 }, { 1,-1,-1 }, { 1,-1,1 }); // Bottom
    addFace({ 1,0,0 }, { 0,0,-1 }, { 1,1,1 }, { 1,-1,1 }, { 1,-1,-1 }, { 1,1,-1 }); // Right
    addFace({ -1,0,0 }, { 0,0,1 }, { -1,1,-1 }, { -1,-1,-1 }, { -1,-1,1 }, { -1,1,1 }); // Left
    return vertices;
}

// 生成球体顶点数据
std::vector<Vertex> GenerateSphere(int latSegments = 30, int lonSegments = 30) {
    std::vector<Vertex> vertices;
    const float PI = 3.14159265359f;
    for (int y = 0; y <= latSegments; ++y) {
        for (int x = 0; x <= lonSegments; ++x) {
            float xSegment = (float)x / (float)lonSegments;
            float ySegment = (float)y / (float)latSegments;
            float xPos = std::cos(xSegment * 2.0f * PI) * std::sin(ySegment * PI);
            float yPos = std::cos(ySegment * PI);
            float zPos = std::sin(xSegment * 2.0f * PI) * std::sin(ySegment * PI);
            glm::vec3 pos(xPos, yPos, zPos);
            glm::vec3 normal = glm::normalize(pos);
            glm::vec2 uv(xSegment, ySegment);
            float theta = xSegment * 2.0f * PI;
            glm::vec3 tangent(-std::sin(theta), 0.0f, std::cos(theta));
            tangent = glm::normalize(tangent);

            if (y < latSegments && x < lonSegments) {
                float xPosNext = std::cos(xSegment * 2.0f * PI) * std::sin((ySegment + 1.0f / latSegments) * PI);
                float yPosNext = std::cos((ySegment + 1.0f / latSegments) * PI);
                float zPosNext = std::sin(xSegment * 2.0f * PI) * std::sin((ySegment + 1.0f / latSegments) * PI);
                glm::vec3 posDown(xPosNext, yPosNext, zPosNext);
                glm::vec3 normalDown = glm::normalize(posDown);
                glm::vec2 uvDown(xSegment, ySegment + 1.0f / latSegments);
                float xPosRight = std::cos((xSegment + 1.0f / lonSegments) * 2.0f * PI) * std::sin(ySegment * PI);
                float yPosRight = std::cos(ySegment * PI);
                float zPosRight = std::sin((xSegment + 1.0f / lonSegments) * 2.0f * PI) * std::sin(ySegment * PI);
                glm::vec3 posRight(xPosRight, yPosRight, zPosRight);
                glm::vec3 normalRight = glm::normalize(posRight);
                glm::vec2 uvRight(xSegment + 1.0f / lonSegments, ySegment);
                float xPosDR = std::cos((xSegment + 1.0f / lonSegments) * 2.0f * PI) * std::sin((ySegment + 1.0f / latSegments) * PI);
                float yPosDR = std::cos((ySegment + 1.0f / latSegments) * PI);
                float zPosDR = std::sin((xSegment + 1.0f / lonSegments) * 2.0f * PI) * std::sin((ySegment + 1.0f / latSegments) * PI);
                glm::vec3 posDR(xPosDR, yPosDR, zPosDR);
                glm::vec3 normalDR = glm::normalize(posDR);
                glm::vec2 uvDR(xSegment + 1.0f / lonSegments, ySegment + 1.0f / latSegments);
                vertices.push_back({ pos, normal, uv, tangent, glm::vec3(0) });
                vertices.push_back({ posDown, normalDown, uvDown, tangent, glm::vec3(0) });
                vertices.push_back({ posRight, normalRight, uvRight, tangent, glm::vec3(0) });
                vertices.push_back({ posRight, normalRight, uvRight, tangent, glm::vec3(0) });
                vertices.push_back({ posDown, normalDown, uvDown, tangent, glm::vec3(0) });
                vertices.push_back({ posDR, normalDR, uvDR, tangent, glm::vec3(0) });
            }
        }
    }
    return vertices;
}

// 加载外部模型
std::vector<Vertex> LoadModel(const std::string& path, int& count) {
    Assimp::Importer importer;
    // 计算切线空间
    const aiScene* scene = importer.ReadFile(path,
        aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_CalcTangentSpace | aiProcess_GenSmoothNormals);
    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
        std::cout << "❌ Assimp Error: " << importer.GetErrorString() << std::endl;
        return {};
    }
    aiMesh* mesh = scene->mMeshes[0];
    std::vector<Vertex> vertices;
    for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
        aiFace face = mesh->mFaces[i];
        for (unsigned int j = 0; j < face.mNumIndices; j++) {
            unsigned int index = face.mIndices[j];
            Vertex vertex;
            vertex.Position = { mesh->mVertices[index].x, mesh->mVertices[index].y, mesh->mVertices[index].z };
            if (mesh->HasNormals()) vertex.Normal = { mesh->mNormals[index].x, mesh->mNormals[index].y, mesh->mNormals[index].z };
            if (mesh->mTextureCoords[0]) vertex.TexCoords = { mesh->mTextureCoords[0][index].x, mesh->mTextureCoords[0][index].y };
            else vertex.TexCoords = { 0.0f, 0.0f };
            if (mesh->HasTangentsAndBitangents()) {
                vertex.Tangent = { mesh->mTangents[index].x, mesh->mTangents[index].y, mesh->mTangents[index].z };
                vertex.Bitangent = { mesh->mBitangents[index].x, mesh->mBitangents[index].y, mesh->mBitangents[index].z };
            }
            vertices.push_back(vertex);
        }
    }
    count = vertices.size();
    return vertices;
}


void processInput(GLFWwindow* window) {
    // ESC 退出
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    // WASD 移动控制
    if (cameraActive) {
        float cameraSpeed = 2.5f * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) cameraPos += cameraSpeed * cameraFront;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) cameraPos -= cameraSpeed * cameraFront;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) cameraPos -= glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) cameraPos += glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
    }

    // 右键：切换鼠标锁定/解锁模式
    if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) {
        if (!rmbPressed) {
            cameraActive = !cameraActive; // 切换状态
            if (cameraActive) {
                // 锁定鼠标并隐藏光标
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                firstMouse = true;
            }
            else {
                // 解锁鼠标并显示光标
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
            rmbPressed = true;
        }
    }
    else {
        rmbPressed = false;
    }
}

void mouse_callback(GLFWwindow* window, double xposIn, double yposIn) {
    if (!cameraActive) return;

    float xpos = static_cast<float>(xposIn);
    float ypos = static_cast<float>(yposIn);

    if (firstMouse) {
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
    }

    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos; 
    lastX = xpos;
    lastY = ypos;

    float sensitivity = 0.1f;
    xoffset *= sensitivity;
    yoffset *= sensitivity;

    yaw += xoffset;
    pitch += yoffset;

    if (pitch > 89.0f) pitch = 89.0f;
    if (pitch < -89.0f) pitch = -89.0f;

    glm::vec3 front;
    front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    front.y = sin(glm::radians(pitch));
    front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

// 鼠标滚轮回调
void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
    if (!cameraActive) return;
    fov -= (float)yoffset;
    if (fov < 1.0f) fov = 1.0f;
    if (fov > 45.0f) fov = 45.0f;
}

// 编译和链接着色器工具函数
unsigned int CreateShader(const char* vCode, const char* fCode) {
    unsigned int v, f, id; int success; char infoLog[512];
    v = glCreateShader(GL_VERTEX_SHADER); glShaderSource(v, 1, &vCode, NULL); glCompileShader(v);
    glGetShaderiv(v, GL_COMPILE_STATUS, &success); if (!success) { glGetShaderInfoLog(v, 512, NULL, infoLog); std::cout << "VS Err: " << infoLog << std::endl; }
    f = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(f, 1, &fCode, NULL); glCompileShader(f);
    glGetShaderiv(f, GL_COMPILE_STATUS, &success); if (!success) { glGetShaderInfoLog(f, 512, NULL, infoLog); std::cout << "FS Err: " << infoLog << std::endl; }
    id = glCreateProgram(); glAttachShader(id, v); glAttachShader(id, f); glLinkProgram(id);
    return id;
}

// 加载纹理工具函数
unsigned int LoadTexture(const char* path) {
    unsigned int textureID;
    glGenTextures(1, &textureID);
    int width, height, nrComponents;
    unsigned char* data = stbi_load(path, &width, &height, &nrComponents, 0);
    if (data) {
        GLenum format = (nrComponents == 1) ? GL_RED : (nrComponents == 3 ? GL_RGB : GL_RGBA);
        glBindTexture(GL_TEXTURE_2D, textureID);
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        stbi_image_free(data);
    }
    else { std::cout << "Texture Failed: " << path << std::endl; }
    return textureID;
}

// 加载 HDR 纹理
unsigned int LoadHDRTexture(const char* path) {
    stbi_set_flip_vertically_on_load(true);
    int width, height, nrComponents;
    float* data = stbi_loadf(path, &width, &height, &nrComponents, 0);
    unsigned int hdrTexture;
    if (data) {
        glGenTextures(1, &hdrTexture);
        glBindTexture(GL_TEXTURE_2D, hdrTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, width, height, 0, GL_RGB, GL_FLOAT, data);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        stbi_image_free(data);
    }
    else { return 0; }
    return hdrTexture;
}

int main() {
    // 初始化 GLFW
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    // 创建窗口
    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "CS7GV3 - Assignmnet 3", NULL, NULL);
    if (window == NULL) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    glewInit();

    // 注册回调函数
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetScrollCallback(window, scroll_callback);

    // 初始化 ImGui
    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    ImGui_ImplGlfw_InitForOpenGL(window, true); ImGui_ImplOpenGL3_Init("#version 330");
    ImGui::StyleColorsDark();
    glEnable(GL_DEPTH_TEST);

    // 创建着色器程序
    unsigned int objectShader = CreateShader(objectVS, objectFS);
    unsigned int skyboxShader = CreateShader(skyboxVS, skyboxFS);

    //加载模型
    int loadedVertexCount = 0;
    std::vector<Vertex> loadedData = LoadModel("teapot.obj", loadedVertexCount);
    unsigned int loadedVAO, loadedVBO;
    glGenVertexArrays(1, &loadedVAO); glGenBuffers(1, &loadedVBO);
    glBindVertexArray(loadedVAO); glBindBuffer(GL_ARRAY_BUFFER, loadedVBO);
    if (!loadedData.empty()) glBufferData(GL_ARRAY_BUFFER, loadedData.size() * sizeof(Vertex), &loadedData[0], GL_STATIC_DRAW);
    // 设置顶点属性指针
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Tangent));
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Bitangent));

    //生成立方体数据
    std::vector<Vertex> cubeData = GenerateCube();
    unsigned int cubeVAO, cubeVBO;
    glGenVertexArrays(1, &cubeVAO); glGenBuffers(1, &cubeVBO);
    glBindVertexArray(cubeVAO); glBindBuffer(GL_ARRAY_BUFFER, cubeVBO);
    glBufferData(GL_ARRAY_BUFFER, cubeData.size() * sizeof(Vertex), &cubeData[0], GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Tangent));
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Bitangent));

    //生成球体数据
    std::vector<Vertex> sphereData = GenerateSphere();
    unsigned int sphereVAO, sphereVBO;
    glGenVertexArrays(1, &sphereVAO); glGenBuffers(1, &sphereVBO);
    glBindVertexArray(sphereVAO); glBindBuffer(GL_ARRAY_BUFFER, sphereVBO);
    glBufferData(GL_ARRAY_BUFFER, sphereData.size() * sizeof(Vertex), &sphereData[0], GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Tangent));
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Bitangent));

    //天空盒数据
    float skyboxVertices[] = {
        -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f,
         1.0f, -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,
        -1.0f,  1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f
    };
    unsigned int skyboxVAO, skyboxVBO;
    glGenVertexArrays(1, &skyboxVAO); glGenBuffers(1, &skyboxVBO);
    glBindVertexArray(skyboxVAO); glBindBuffer(GL_ARRAY_BUFFER, skyboxVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(skyboxVertices), &skyboxVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);

    // 默认材质
    unsigned int diffuseMapDefault = LoadTexture("diffuse.jpg");
    unsigned int normalMapDefault = LoadTexture("normal.jpg");
    // 金属材质
    unsigned int diffuseMapMetal = LoadTexture("metal_diffuse.jpg");
    unsigned int normalMapMetal = LoadTexture("metal_normal.jpg");
    // 木头材质
    unsigned int diffuseMapWood = LoadTexture("wood_diffuse.jpg");
    unsigned int normalMapWood = LoadTexture("wood_normal.jpg");

    // 加载 HDR 环境贴图
    unsigned int hdrTexture = LoadHDRTexture("mirrored_hall_4k.hdr");

    // 设置 Shader 采样器位置
    glUseProgram(objectShader);
    glUniform1i(glGetUniformLocation(objectShader, "diffuseMap"), 0);
    glUniform1i(glGetUniformLocation(objectShader, "normalMap"), 1);
    glUseProgram(skyboxShader);
    glUniform1i(glGetUniformLocation(skyboxShader, "equirectangularMap"), 0);

    glm::vec3 lightPos(0.5f, 1.0f, 2.0f);

    int mappingMode = 1; // 默认开启 Normal Mapping
    float scale = 1.0f;  // 模型缩放
    bool autoRotate = true; // 默认开启自动旋转
    float objRotation = 0.0f; // 旋转角度
    float bumpStrength = 10.0f; // 凹凸强度

    while (!glfwWindowShouldClose(window)) {
        float currentFrame = glfwGetTime();
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        // 处理键盘鼠标输入
        processInput(window);

        // SPACE 键: 切换模型
        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS) {
            if (!spacePressed) {
                currentModel = (ModelType)((currentModel + 1) % 3);
                spacePressed = true;
            }
        }
        else { spacePressed = false; }

        // TAB 键: 切换材质
        if (glfwGetKey(window, GLFW_KEY_TAB) == GLFW_PRESS) {
            if (!tabPressed) {
                currentMaterial = (MaterialType)((currentMaterial + 1) % 3);
                tabPressed = true;
            }
        }
        else { tabPressed = false; }

        //自动旋转逻辑
        if (autoRotate) {
            objRotation += 0.5f * deltaTime;
        }

        glfwPollEvents();
        // 清屏
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // ImGui 新帧
        ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();

        // 视图变换
        glm::mat4 projection = glm::perspective(glm::radians(fov), (float)SCR_WIDTH / SCR_HEIGHT, 0.1f, 100.0f);
        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);

        //绘制物体
        glUseProgram(objectShader);
        glm::mat4 model = glm::mat4(1.0f);

        model = glm::rotate(model, objRotation, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(scale));

        // 传递 Uniform 变量
        glUniformMatrix4fv(glGetUniformLocation(objectShader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glUniformMatrix4fv(glGetUniformLocation(objectShader, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(objectShader, "model"), 1, GL_FALSE, glm::value_ptr(model));
        glUniform3fv(glGetUniformLocation(objectShader, "lightPos"), 1, glm::value_ptr(lightPos));
        glUniform3f(glGetUniformLocation(objectShader, "viewPos"), cameraPos.x, cameraPos.y, cameraPos.z);
        // 传递 Mapping Mode 和 Bump Scale
        glUniform1i(glGetUniformLocation(objectShader, "mappingMode"), mappingMode);
        glUniform1f(glGetUniformLocation(objectShader, "bumpScale"), bumpStrength);

        // 根据当前选择的材质绑定纹理
        unsigned int activeDiffuse = 0;
        unsigned int activeNormal = 0;
        switch (currentMaterial) {
        case MAT_DEFAULT: activeDiffuse = diffuseMapDefault; activeNormal = normalMapDefault; break;
        case MAT_METAL:   activeDiffuse = diffuseMapMetal;   activeNormal = normalMapMetal;   break;
        case MAT_WOOD:    activeDiffuse = diffuseMapWood;    activeNormal = normalMapWood;    break;
        }
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, activeDiffuse);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, activeNormal);

        // 绘制当前选择的模型
        if (currentModel == MODEL_LOADED) {
            glBindVertexArray(loadedVAO);
            if (loadedVertexCount > 0) glDrawArrays(GL_TRIANGLES, 0, loadedVertexCount);
        }
        else if (currentModel == MODEL_CUBE) {
            glBindVertexArray(cubeVAO);
            glDrawArrays(GL_TRIANGLES, 0, cubeData.size());
        }
        else if (currentModel == MODEL_SPHERE) {
            glBindVertexArray(sphereVAO);
            glDrawArrays(GL_TRIANGLES, 0, sphereData.size());
        }

        // Render Skybox
        glDepthFunc(GL_LEQUAL); // 更改深度测试条件
        glUseProgram(skyboxShader);
        glm::mat4 skyView = glm::mat4(glm::mat3(view)); // 移除位移
        glUniformMatrix4fv(glGetUniformLocation(skyboxShader, "view"), 1, GL_FALSE, glm::value_ptr(skyView));
        glUniformMatrix4fv(glGetUniformLocation(skyboxShader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, hdrTexture);
        glBindVertexArray(skyboxVAO);
        glDrawArrays(GL_TRIANGLES, 0, 36);
        glDepthFunc(GL_LESS); 

        // GUI 渲染
        ImGui::Begin("Controls");
        ImGui::Text("Key Bindings:");
        ImGui::BulletText("[RMB]   : Lock/Unlock Mouse");
        ImGui::BulletText("[TAB]   : Switch Material");
        ImGui::BulletText("[SPACE] : Switch Model");
        ImGui::Separator();

        ImGui::Text("Mapping Technique:");
        // 单选框切换映射模式
        ImGui::RadioButton("None", &mappingMode, 0); ImGui::SameLine();
        ImGui::RadioButton("Normal Map", &mappingMode, 1); ImGui::SameLine();
        ImGui::RadioButton("Bump Map", &mappingMode, 2);

        // Bump 强度滑块
        if (mappingMode == 2) {
            ImGui::SliderFloat("Bump Strength", &bumpStrength, 0.0f, 50.0f);
        }

        ImGui::Separator();
        // 自动旋转控制
        ImGui::Checkbox("Auto Rotate", &autoRotate);
        ImGui::SliderFloat("Scale", &scale, 0.1f, 5.0f);
        ImGui::SliderFloat3("Light Pos", &lightPos.x, -5.0f, 5.0f);
        ImGui::End();

        ImGui::Render(); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext();
    glfwTerminate();
    return 0;
}