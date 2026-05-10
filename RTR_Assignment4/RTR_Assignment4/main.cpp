#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <iostream>
#include <vector>
#include <string>
#include <algorithm>


const unsigned int SCR_WIDTH = 1920;
const unsigned int SCR_HEIGHT = 1080;


// 全局变量

// 摄像机参数
glm::vec3 cameraPos = glm::vec3(0.0f, 2.0f, 6.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);

// 鼠标交互状态
bool firstMouse = true;
float yaw = -90.0f;
float pitch = -20.0f;
float lastX = SCR_WIDTH / 2.0;
float lastY = SCR_HEIGHT / 2.0;
float fov = 45.0f;
bool cameraActive = false; // 右键激活视角控制
bool rmbPressed = false;  

// 按键状态
bool tabPressed = false;

// 时间
float deltaTime = 0.0f;
float lastFrame = 0.0f;

// 材质管理
// 0:Default, 1:Metal, 2:Wood, 3:Checkerboard, 4:Colored Mipmaps
int currentMaterialIndex = 0;
unsigned int materials[5];

// UI控制开关
bool showFloor = true;
bool showModels = true;

// 地面和模型的 Shader
const char* planeVS = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoords;

out vec2 TexCoords;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform float uvScale; 

void main() {
    TexCoords = aTexCoords * uvScale; 
    gl_Position = projection * view * model * vec4(aPos, 1.0);
}
)";

const char* planeFS = R"(
#version 330 core
out vec4 FragColor;

in vec2 TexCoords;

uniform sampler2D texture1; 

void main() {
    // 简单的纹理采样，具体的过滤方式 (Linear/Nearest/Mipmap) 由主程序中的 glTexParameteri 控制
    FragColor = texture(texture1, TexCoords);
}
)";

// 天空盒 Shader
const char* skyboxVS = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
out vec3 WorldPos;
uniform mat4 projection;
uniform mat4 view;
void main() {
    WorldPos = aPos;
    mat4 rotView = mat4(mat3(view)); 
    vec4 clipPos = projection * rotView * vec4(WorldPos, 1.0);
    gl_Position = clipPos.xyww;
}
)";

const char* skyboxFS = R"(
#version 330 core
out vec4 FragColor;
in vec3 WorldPos;
uniform sampler2D equirectangularMap;

const vec2 invAtan = vec2(0.1591, 0.3183);
vec2 SampleSphericalMap(vec3 v) {
    vec2 uv = vec2(atan(v.z, v.x), asin(v.y));
    uv *= invAtan; uv += 0.5; return uv;
}

void main() {
    vec2 uv = SampleSphericalMap(normalize(WorldPos)); 
    vec3 color = texture(equirectangularMap, uv).rgb;
    
    //Tone Mapping
    color = color / (color + vec3(1.0)); 
    color = pow(color, vec3(1.0/2.2)); 
    FragColor = vec4(color, 1.0);
}
)";

// 编译 Shader 的通用模板
unsigned int CreateShader(const char* vCode, const char* fCode) {
    unsigned int v, f, id; int success; char infoLog[512];
    v = glCreateShader(GL_VERTEX_SHADER); glShaderSource(v, 1, &vCode, NULL); glCompileShader(v);
    glGetShaderiv(v, GL_COMPILE_STATUS, &success);
    if (!success) { glGetShaderInfoLog(v, 512, NULL, infoLog); std::cout << "VS Err: " << infoLog << std::endl; }

    f = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(f, 1, &fCode, NULL); glCompileShader(f);
    glGetShaderiv(f, GL_COMPILE_STATUS, &success);
    if (!success) { glGetShaderInfoLog(f, 512, NULL, infoLog); std::cout << "FS Err: " << infoLog << std::endl; }

    id = glCreateProgram(); glAttachShader(id, v); glAttachShader(id, f); glLinkProgram(id);
    glDeleteShader(v); glDeleteShader(f);
    return id;
}

// 加载普通图片纹理
unsigned int LoadTexture(const char* path) {
    unsigned int textureID = 0;
    int width, height, nrComponents;

    // 强制1字节对齐，防止奇数宽度的图片加载歪斜
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    unsigned char* data = stbi_load(path, &width, &height, &nrComponents, 0);
    if (data) {
        glGenTextures(1, &textureID);
        GLenum format = (nrComponents == 1) ? GL_RED : (nrComponents == 3 ? GL_RGB : GL_RGBA);
        glBindTexture(GL_TEXTURE_2D, textureID);
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D); // 生成Mipmap链

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        // 默认先设一个Linear Filter，主循环里会被动态覆盖
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        stbi_image_free(data);
    }
    else {
        std::cout << "Texture failed to load (fallback active): " << path << std::endl;
    }
    return textureID;
}

// 加载 .hdr 格式的环境贴图
unsigned int LoadHDRTexture(const char* path) {
    stbi_set_flip_vertically_on_load(true);
    int width, height, nrComponents;
    float* data = stbi_loadf(path, &width, &height, &nrComponents, 0);
    unsigned int hdrTexture = 0;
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
    return hdrTexture;
}

// 生成彩色 Mipmap 纹理
// 每一层 Mipmap 都是不同的纯色
// Level 0: 红, Level 1: 绿, Level 2: 蓝...
unsigned int GenerateColoredMipmapTexture() {
    unsigned int textureID;
    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_2D, textureID);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    int size = 512;
    int level = 0;

    struct Color { unsigned char r, g, b; };
    Color colors[] = {
        {255, 0, 0},   // L0: Red
        {0, 255, 0},   // L1: Green
        {0, 0, 255},   // L2: Blue
        {255, 255, 0}, // L3: Yellow
        {0, 255, 255}, // L4: Cyan
        {255, 0, 255}, // L5: Magenta
        {255, 255, 255}, // L6: White
        {128, 128, 128}, // L7: Grey
        {128, 0, 128},   // L8: Purple
        {50, 50, 50}     // L9: Dark
    };

    // 手动上传每一层数据
    while (size >= 1) {
        std::vector<unsigned char> data(size * size * 3);
        Color c = colors[level % 10];
        for (int i = 0; i < size * size; ++i) {
            data[i * 3] = c.r; data[i * 3 + 1] = c.g; data[i * 3 + 2] = c.b;
        }
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGB, size, size, 0, GL_RGB, GL_UNSIGNED_BYTE, data.data());
        size /= 2;
        level++;
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return textureID;
}

// 递归处理 Assimp 节点
void ProcessNode(aiNode* node, const aiScene* scene, std::vector<float>& vertices) {
    for (unsigned int i = 0; i < node->mNumMeshes; i++) {
        aiMesh* mesh = scene->mMeshes[node->mMeshes[i]];
        for (unsigned int f = 0; f < mesh->mNumFaces; f++) {
            aiFace face = mesh->mFaces[f];
            for (unsigned int j = 0; j < face.mNumIndices; j++) {
                unsigned int idx = face.mIndices[j];
                // 提取位置
                vertices.push_back(mesh->mVertices[idx].x);
                vertices.push_back(mesh->mVertices[idx].y);
                vertices.push_back(mesh->mVertices[idx].z);
                // 提取UV
                if (mesh->mTextureCoords[0]) {
                    vertices.push_back(mesh->mTextureCoords[0][idx].x);
                    vertices.push_back(mesh->mTextureCoords[0][idx].y);
                }
                else {
                    vertices.push_back(0.0f); vertices.push_back(0.0f);
                }
            }
        }
    }
    for (unsigned int i = 0; i < node->mNumChildren; i++) {
        ProcessNode(node->mChildren[i], scene, vertices);
    }
}

// 加载外部 .obj 模型
bool LoadModel(const std::string& path, std::vector<float>& outVertices, int& outCount) {
    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(path, aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_GenSmoothNormals);
    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
        std::cout << "ERROR::ASSIMP::" << importer.GetErrorString() << std::endl;
        return false;
    }
    outVertices.clear();
    ProcessNode(scene->mRootNode, scene, outVertices);
    outCount = outVertices.size() / 5;
    std::cout << "Assimp Loaded: " << path << " (" << outCount << " vertices)" << std::endl;
    return true;
}

// 手搓立方体数据
std::vector<float> GenerateCube() {
    return {
        // 后
        -0.5f,-0.5f,-0.5f, 0.0f,0.0f, 0.5f,0.5f,-0.5f, 1.0f,1.0f, 0.5f,-0.5f,-0.5f, 1.0f,0.0f,
        0.5f,0.5f,-0.5f, 1.0f,1.0f, -0.5f,-0.5f,-0.5f, 0.0f,0.0f, -0.5f,0.5f,-0.5f, 0.0f,1.0f,
        // 前
        -0.5f,-0.5f, 0.5f, 0.0f,0.0f, 0.5f,-0.5f, 0.5f, 1.0f,0.0f, 0.5f,0.5f, 0.5f, 1.0f,1.0f,
        0.5f,0.5f, 0.5f, 1.0f,1.0f, -0.5f,0.5f, 0.5f, 0.0f,1.0f, -0.5f,-0.5f, 0.5f, 0.0f,0.0f,
        // 左
        -0.5f, 0.5f, 0.5f, 1.0f,0.0f, -0.5f, 0.5f,-0.5f, 1.0f,1.0f, -0.5f,-0.5f,-0.5f, 0.0f,1.0f,
        -0.5f,-0.5f,-0.5f, 0.0f,1.0f, -0.5f,-0.5f, 0.5f, 0.0f,0.0f, -0.5f, 0.5f, 0.5f, 1.0f,0.0f,
        // 右
         0.5f, 0.5f, 0.5f, 1.0f,0.0f, 0.5f,-0.5f,-0.5f, 0.0f,1.0f, 0.5f, 0.5f,-0.5f, 1.0f,1.0f,
         0.5f,-0.5f,-0.5f, 0.0f,1.0f, 0.5f, 0.5f, 0.5f, 1.0f,0.0f, 0.5f,-0.5f, 0.5f, 0.0f,0.0f,
         // 下
         -0.5f,-0.5f,-0.5f, 0.0f,1.0f, 0.5f,-0.5f,-0.5f, 1.0f,1.0f, 0.5f,-0.5f, 0.5f, 1.0f,0.0f,
         0.5f,-0.5f, 0.5f, 1.0f,0.0f, -0.5f,-0.5f, 0.5f, 0.0f,0.0f, -0.5f,-0.5f,-0.5f, 0.0f,1.0f,
         // 上
         -0.5f, 0.5f,-0.5f, 0.0f,1.0f, 0.5f, 0.5f, 0.5f, 1.0f,0.0f, 0.5f, 0.5f,-0.5f, 1.0f,1.0f,
         0.5f, 0.5f, 0.5f, 1.0f,0.0f, -0.5f, 0.5f,-0.5f, 0.0f,1.0f, -0.5f, 0.5f, 0.5f, 0.0f,0.0f
    };
}

// 手搓球体数据
void GenerateSphere(unsigned int& vao, int& count) {
    std::vector<float> data;
    std::vector<unsigned int> indices;
    const unsigned int X_SEG = 64, Y_SEG = 64;
    const float PI = 3.14159265359f;

    for (unsigned int x = 0; x <= X_SEG; ++x) {
        for (unsigned int y = 0; y <= Y_SEG; ++y) {
            float xSeg = (float)x / X_SEG, ySeg = (float)y / Y_SEG;
            float xPos = cos(xSeg * 2.0f * PI) * sin(ySeg * PI);
            float yPos = cos(ySeg * PI);
            float zPos = sin(xSeg * 2.0f * PI) * sin(ySeg * PI);
            data.push_back(xPos); data.push_back(yPos); data.push_back(zPos);
            data.push_back(xSeg); data.push_back(ySeg);
        }
    }
    for (unsigned int y = 0; y < Y_SEG; ++y) {
        for (unsigned int x = 0; x <= X_SEG; ++x) {
            indices.push_back(y * (X_SEG + 1) + x);
            indices.push_back((y + 1) * (X_SEG + 1) + x);
        }
    }
    count = indices.size();
    unsigned int vbo, ebo;
    glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ebo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(float), &data[0], GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), &indices[0], GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
}


// 输入处理
void processInput(GLFWwindow* window) {
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, true);

    // 如果鼠标被UI捕获，就不处理摄像机移动
    if (!cameraActive && ImGui::GetIO().WantCaptureMouse) return;

    // TAB 切换 5 种材质
    if (glfwGetKey(window, GLFW_KEY_TAB) == GLFW_PRESS) {
        if (!tabPressed) {
            currentMaterialIndex = (currentMaterialIndex + 1) % 5;
            tabPressed = true;
            std::cout << "Switched to Material: " << currentMaterialIndex << std::endl;
        }
    }
    else {
        tabPressed = false;
    }

    // 右键切换鼠标模式
    if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) {
        if (!rmbPressed) {
            cameraActive = !cameraActive;
            glfwSetInputMode(window, GLFW_CURSOR, cameraActive ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
            firstMouse = true;
            rmbPressed = true;
        }
    }
    else {
        rmbPressed = false;
    }

    // WASD
    if (cameraActive) {
        float speed = 5.5f * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) cameraPos += speed * cameraFront;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) cameraPos -= speed * cameraFront;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) cameraPos -= glm::normalize(glm::cross(cameraFront, cameraUp)) * speed;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) cameraPos += glm::normalize(glm::cross(cameraFront, cameraUp)) * speed;
    }
}

void mouse_callback(GLFWwindow* window, double xposIn, double yposIn) {
    if (!cameraActive) return;
    float xpos = (float)xposIn; float ypos = (float)yposIn;
    if (firstMouse) { lastX = xpos; lastY = ypos; firstMouse = false; }

    float xoffset = (xpos - lastX) * 0.1f;
    float yoffset = (lastY - ypos) * 0.1f;
    lastX = xpos; lastY = ypos;

    yaw += xoffset; pitch += yoffset;
    if (pitch > 89.0f) pitch = 89.0f; if (pitch < -89.0f) pitch = -89.0f;

    glm::vec3 front;
    front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    front.y = sin(glm::radians(pitch));
    front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
    if (!cameraActive) return;
    fov -= (float)yoffset;
    if (fov < 1.0f) fov = 1.0f; if (fov > 45.0f) fov = 45.0f;
}



int main() {
    // 初始化 GLFW
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    // 抗锯齿
    glfwWindowHint(GLFW_SAMPLES, 4);

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "CS7GV3 - Assignment 4", NULL, NULL);
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE; glewInit();

    // 设置回调
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetScrollCallback(window, scroll_callback);

    glEnable(GL_MULTISAMPLE); // 启用MSAA

    // 初始化 ImGui
    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    ImGui_ImplGlfw_InitForOpenGL(window, true); ImGui_ImplOpenGL3_Init("#version 330");
    ImGui::StyleColorsDark();
    glEnable(GL_DEPTH_TEST);

    // 编译 Shader
    unsigned int planeShader = CreateShader(planeVS, planeFS);
    unsigned int skyboxShader = CreateShader(skyboxVS, skyboxFS);

    // 加载几何体数据
    float planeVertices[] = {
        50.0f,-1.0f,50.0f,1.0f,0.0f, -50.0f,-1.0f,50.0f,0.0f,0.0f, -50.0f,-1.0f,-50.0f,0.0f,1.0f,
        50.0f,-1.0f,50.0f,1.0f,0.0f, -50.0f,-1.0f,-50.0f,0.0f,1.0f, 50.0f,-1.0f,-50.0f,1.0f,1.0f
    };
    unsigned int planeVAO, planeVBO;
    glGenVertexArrays(1, &planeVAO); glGenBuffers(1, &planeVBO);
    glBindVertexArray(planeVAO); glBindBuffer(GL_ARRAY_BUFFER, planeVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(planeVertices), planeVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));

    // 天空盒顶点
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
    glBufferData(GL_ARRAY_BUFFER, sizeof(skyboxVertices), skyboxVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);

    // 模型数据
    unsigned int cubeVAO, cubeVBO;
    std::vector<float> cubeData = GenerateCube();
    glGenVertexArrays(1, &cubeVAO); glGenBuffers(1, &cubeVBO);
    glBindVertexArray(cubeVAO); glBindBuffer(GL_ARRAY_BUFFER, cubeVBO);
    glBufferData(GL_ARRAY_BUFFER, cubeData.size() * sizeof(float), cubeData.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));

    unsigned int sphereVAO; int sphereCount;
    GenerateSphere(sphereVAO, sphereCount);

    unsigned int teapotVAO = 0, teapotVBO = 0; int teapotCount = 0;
    std::vector<float> teapotData;
    if (LoadModel("teapot.obj", teapotData, teapotCount)) {
        glGenVertexArrays(1, &teapotVAO); glGenBuffers(1, &teapotVBO);
        glBindVertexArray(teapotVAO); glBindBuffer(GL_ARRAY_BUFFER, teapotVBO);
        glBufferData(GL_ARRAY_BUFFER, teapotData.size() * sizeof(float), teapotData.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    }

    // 生成棋盘格纹理
    unsigned int floorTexture;
    {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        int w = 512, h = 512;
        std::vector<unsigned char> cData(w * h * 3);
        for (int i = 0; i < w * h; ++i) {
            int c = ((i % w / 32 + i / w / 32) % 2 == 0) ? 255 : 30;
            cData[i * 3] = c; cData[i * 3 + 1] = c; cData[i * 3 + 2] = c;
        }
        glGenTextures(1, &floorTexture);
        glBindTexture(GL_TEXTURE_2D, floorTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, cData.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }

    // 生成彩色 Mipmap 纹理
    unsigned int coloredMipmapTexture = GenerateColoredMipmapTexture();

    // 加载图片素材
    materials[0] = LoadTexture("diffuse.jpg");
    materials[1] = LoadTexture("metal_diffuse.jpg");
    materials[2] = LoadTexture("wood_diffuse.jpg");
    materials[3] = floorTexture; // 棋盘格
    materials[4] = coloredMipmapTexture; // 彩色Mip

    unsigned int hdrTexture = LoadHDRTexture("citrus_orchard_road_puresky_4k.hdr");

    glUseProgram(planeShader);
    glUniform1i(glGetUniformLocation(planeShader, "texture1"), 0);
    glUseProgram(skyboxShader);
    glUniform1i(glGetUniformLocation(skyboxShader, "equirectangularMap"), 0);

    // 默认UI状态
    int filterMode = 5; // 默认三线性过滤
    const char* items[] = {
        "No Mipmap (Nearest)",
        "No Mipmap (Linear)",
        "Nearest Tex / Nearest Mip",
        "Nearest Tex / Linear Mip",
        "Linear Tex / Nearest Mip",
        "Linear Tex / Linear Mip"
    };
    float uvScale = 40.0f; // 默认平铺密度
    bool useAnisotropy = true;
    float anisotropy = 16.0f;

    while (!glfwWindowShouldClose(window)) {
        float currentFrame = glfwGetTime(); deltaTime = currentFrame - lastFrame; lastFrame = currentFrame;
        processInput(window);
        glfwPollEvents();

        glClearColor(0.1f, 0.1f, 0.1f, 1.0f); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // UI 帧开始
        ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();

        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);
        glm::mat4 proj = glm::perspective(glm::radians(fov), (float)SCR_WIDTH / SCR_HEIGHT, 0.1f, 100.0f);

        glDisable(GL_CULL_FACE);
        glUseProgram(planeShader);
        glUniformMatrix4fv(glGetUniformLocation(planeShader, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(planeShader, "projection"), 1, GL_FALSE, glm::value_ptr(proj));

        // 绘制地面
        if (showFloor) {
            glActiveTexture(GL_TEXTURE0);
            // 如果当前是彩色模式，强制使用彩色纹理
            if (currentMaterialIndex == 4) glBindTexture(GL_TEXTURE_2D, coloredMipmapTexture);
            else glBindTexture(GL_TEXTURE_2D, floorTexture);

            GLint minF, magF;
            if (filterMode == 0) { minF = GL_NEAREST; magF = GL_NEAREST; }
            else if (filterMode == 1) { minF = GL_LINEAR; magF = GL_LINEAR; }
            else if (filterMode == 2) { minF = GL_NEAREST_MIPMAP_NEAREST; magF = GL_NEAREST; }
            else if (filterMode == 3) { minF = GL_NEAREST_MIPMAP_LINEAR; magF = GL_NEAREST; }
            else if (filterMode == 4) { minF = GL_LINEAR_MIPMAP_NEAREST; magF = GL_LINEAR; }
            else { minF = GL_LINEAR_MIPMAP_LINEAR; magF = GL_LINEAR; } // Trilinear

            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minF);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magF);

            // 各向异性过滤
            if (useAnisotropy) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, anisotropy);
            else glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1.0f);

            glm::mat4 model = glm::mat4(1.0f);
            glUniformMatrix4fv(glGetUniformLocation(planeShader, "model"), 1, GL_FALSE, glm::value_ptr(model));
            glUniform1f(glGetUniformLocation(planeShader, "uvScale"), uvScale);

            glBindVertexArray(planeVAO); glDrawArrays(GL_TRIANGLES, 0, 6);
        }

        //  绘制模型
        if (showModels) {
            unsigned int currentTex = materials[currentMaterialIndex];
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, currentTex);

            float modelTiling = (currentMaterialIndex >= 3) ? 10.0f : 1.0f;
            glUniform1f(glGetUniformLocation(planeShader, "uvScale"), modelTiling);

            // 保持和地面一样的过滤逻辑
            GLint minF, magF;
            if (filterMode == 0) { minF = GL_NEAREST; magF = GL_NEAREST; }
            else if (filterMode == 1) { minF = GL_LINEAR; magF = GL_LINEAR; }
            else if (filterMode == 2) { minF = GL_NEAREST_MIPMAP_NEAREST; magF = GL_NEAREST; }
            else if (filterMode == 3) { minF = GL_NEAREST_MIPMAP_LINEAR; magF = GL_NEAREST; }
            else if (filterMode == 4) { minF = GL_LINEAR_MIPMAP_NEAREST; magF = GL_LINEAR; }
            else { minF = GL_LINEAR_MIPMAP_LINEAR; magF = GL_LINEAR; }

            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minF);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magF);

            if (useAnisotropy) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, anisotropy);
            else glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1.0f);

            float rot = (float)glfwGetTime();

            // 绘制 Cube
            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, glm::vec3(-3.0f, 0.5f, 0.0f));
            model = glm::rotate(model, rot, glm::vec3(0.5f, 1.0f, 0.0f));
            glUniformMatrix4fv(glGetUniformLocation(planeShader, "model"), 1, GL_FALSE, glm::value_ptr(model));
            glBindVertexArray(cubeVAO); glDrawArrays(GL_TRIANGLES, 0, 36);

            // 绘制 Sphere
            model = glm::mat4(1.0f);
            model = glm::translate(model, glm::vec3(0.0f, 0.5f, 0.0f));
            model = glm::rotate(model, rot, glm::vec3(0.0f, 1.0f, 0.0f));
            glUniformMatrix4fv(glGetUniformLocation(planeShader, "model"), 1, GL_FALSE, glm::value_ptr(model));
            glBindVertexArray(sphereVAO); glDrawElements(GL_TRIANGLE_STRIP, sphereCount, GL_UNSIGNED_INT, 0);

            // 绘制 Teapot
            if (teapotVAO != 0) {
                model = glm::mat4(1.0f);
                model = glm::translate(model, glm::vec3(3.0f, 0.5f, 0.0f));
                model = glm::rotate(model, rot, glm::vec3(0.0f, 1.0f, 0.0f));
                model = glm::scale(model, glm::vec3(0.5f));
                glUniformMatrix4fv(glGetUniformLocation(planeShader, "model"), 1, GL_FALSE, glm::value_ptr(model));
                glBindVertexArray(teapotVAO); glDrawArrays(GL_TRIANGLES, 0, teapotCount);
            }
        }

        //绘制天空盒
        glDepthFunc(GL_LEQUAL);
        glUseProgram(skyboxShader);
        glm::mat4 skyView = glm::mat4(glm::mat3(view)); // 移除位移
        glUniformMatrix4fv(glGetUniformLocation(skyboxShader, "view"), 1, GL_FALSE, glm::value_ptr(skyView));
        glUniformMatrix4fv(glGetUniformLocation(skyboxShader, "projection"), 1, GL_FALSE, glm::value_ptr(proj));
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, hdrTexture);
        glBindVertexArray(skyboxVAO); glDrawArrays(GL_TRIANGLES, 0, 36);
        glDepthFunc(GL_LESS);

        // UI
        ImGui::Begin("Assignment 4 Controls");
        ImGui::Text("Visibility:");
        ImGui::Checkbox("Show Floor", &showFloor);
        ImGui::Checkbox("Show Models", &showModels);
        ImGui::Separator();

        ImGui::Text("Material (Press TAB): %d", currentMaterialIndex);
        if (currentMaterialIndex == 0) ImGui::Text("Type: Default");
        if (currentMaterialIndex == 1) ImGui::Text("Type: Metal");
        if (currentMaterialIndex == 2) ImGui::Text("Type: Wood");
        if (currentMaterialIndex == 3) ImGui::Text("Type: Checkerboard");
        if (currentMaterialIndex == 4) ImGui::Text("Type: Colored Mipmaps");

        ImGui::Separator();
        ImGui::Combo("Filter Mode", &filterMode, items, 6);
        ImGui::SliderFloat("Floor Tiling", &uvScale, 1.0f, 200.0f);

        ImGui::Checkbox("Anisotropy", &useAnisotropy);
        if (useAnisotropy) {
            ImGui::SliderFloat("Aniso Level", &anisotropy, 1.0f, 16.0f);
        }

        ImGui::End();

        ImGui::Render(); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    // 清理
    glDeleteVertexArrays(1, &planeVAO); glDeleteBuffers(1, &planeVBO);
    glDeleteVertexArrays(1, &skyboxVAO); glDeleteBuffers(1, &skyboxVBO);
    glDeleteVertexArrays(1, &cubeVAO); glDeleteBuffers(1, &cubeVBO);
    glDeleteVertexArrays(1, &sphereVAO);
    if (teapotVAO) { glDeleteVertexArrays(1, &teapotVAO); glDeleteBuffers(1, &teapotVBO); }

    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext();
    glfwTerminate();
    return 0;
}