#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <sstream>    
#include <iomanip>     

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include <GL/glew.h>
#include <GL/freeglut.h>

#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/gtc/type_ptr.hpp"

// Global Variables
unsigned int SCR_WIDTH = 800;
unsigned int SCR_HEIGHT = 600;
unsigned int shaderProgram;
unsigned int VAO, VBO;
int monkeyVertexCount = 0;

// --- Interactive Parameters
float g_shininess = 64.0f;
float g_specularStr = 1.5f;
float g_roughness = 0.3f;
float g_metalness = 0.5f;

// --- Animation Control ---
bool g_isPaused = false;
float g_animTime = 0.0f;
float g_lastFrameTime = 0.0f;

// ==========================================
//  Custom Simple GUI System (Added Part)
// ==========================================
struct Slider {
    std::string label;
    float* valPtr;      // Pointer to the variable it modifies
    float minVal, maxVal;
    float x, y, w, h;   // Screen coordinates (x,y is top-left corner)
    bool isDragging;

    // Check if the mouse clicks on the slider area
    bool hitTest(int mx, int my) {
        return mx >= x && mx <= x + w && my >= y && my <= y + h;
    }

    // Update value according to mouse position
    void updateValue(int mx) {
        float t = (float)(mx - x) / w; // Calculate ratio 0.0 ~ 1.0
        t = std::max(0.0f, std::min(t, 1.0f)); // Clamp between 0 and 1
        *valPtr = minVal + t * (maxVal - minVal);
    }
};

// Define 4 sliders
std::vector<Slider> uiSliders;

void initGUI() {
    //Var Pointer: Min Max X Y Width Height
    uiSliders.push_back({ "Shininess",      &g_shininess,     2.0f,  256.0f, 20,  20, 200, 20, false });
    uiSliders.push_back({ "Specular Str",   &g_specularStr,   0.0f,  3.0f,   20,  60, 200, 20, false });
    uiSliders.push_back({ "Roughness",      &g_roughness,     0.001f,1.0f,   20,  100,200, 20, false });
    uiSliders.push_back({ "Metalness",      &g_metalness,     0.0f,  1.0f,   20,  140,200, 20, false });
}

// Text rendering utility function
void renderText(float x, float y, const std::string& text) {
    glRasterPos2f(x, y);
    for (char c : text) {
        glutBitmapCharacter(GLUT_BITMAP_HELVETICA_12, c);
    }
}

// Main GUI drawing function
void drawGUI() {
    glUseProgram(0); 

    // Set 2D orthographic projection
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0, SCR_WIDTH, SCR_HEIGHT, 0); // Note: Y-axis points down

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST); // Disable depth test to ensure UI is always on top

    // 2. Iterate and draw all sliders
    for (const auto& s : uiSliders) {
        // Background track (dark gray)
        glColor3f(0.3f, 0.3f, 0.3f);
        glBegin(GL_QUADS);
        glVertex2f(s.x, s.y);
        glVertex2f(s.x + s.w, s.y);
        glVertex2f(s.x + s.w, s.y + s.h);
        glVertex2f(s.x, s.y + s.h);
        glEnd();

        // Fill bar (width calculated by value, green)
        float t = (*s.valPtr - s.minVal) / (s.maxVal - s.minVal);
        float fillW = t * s.w;

        glColor3f(0.4f, 0.8f, 0.4f); // Bright green
        glBegin(GL_QUADS);
        glVertex2f(s.x, s.y);
        glVertex2f(s.x + fillW, s.y);
        glVertex2f(s.x + fillW, s.y + s.h);
        glVertex2f(s.x, s.y + s.h);
        glEnd();

        // Border (white)
        glColor3f(1.0f, 1.0f, 1.0f);
        glLineWidth(1.0f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(s.x, s.y);
        glVertex2f(s.x + s.w, s.y);
        glVertex2f(s.x + s.w, s.y + s.h);
        glVertex2f(s.x, s.y + s.h);
        glEnd();

        // Text label (name + value)
        std::stringstream ss;
        ss << s.label << ": " << std::fixed << std::setprecision(2) << *s.valPtr;
        // Move text up a bit to avoid being covered by the slider
        renderText(s.x, s.y + 15, ss.str());
    }

    // Restore 3D rendering state
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
}

// Mouse click event callback
void mouseCallback(int button, int state, int x, int y) {
    if (button == GLUT_LEFT_BUTTON) {
        if (state == GLUT_DOWN) {
            for (auto& s : uiSliders) {
                if (s.hitTest(x, y)) {
                    s.isDragging = true;
                    s.updateValue(x);
                }
            }
        }
        else if (state == GLUT_UP) {
            for (auto& s : uiSliders) s.isDragging = false;
        }
    }
}

// Mouse movement event callback
void motionCallback(int x, int y) {
    bool uiUpdated = false;
    for (auto& s : uiSliders) {
        if (s.isDragging) {
            s.updateValue(x);
            uiUpdated = true;
        }
    }
    if (uiUpdated) glutPostRedisplay();
}

// Model loading function
bool loadModel(const std::string& path, std::vector<float>& outData, int& outCount) {
    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(path,
        aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_FlipUVs);

    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
        std::cout << "ERROR::ASSIMP::" << importer.GetErrorString() << std::endl;
        return false;
    }
    aiMesh* mesh = scene->mMeshes[0];

    for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
        aiFace face = mesh->mFaces[i];
        for (unsigned int j = 0; j < face.mNumIndices; j++) {
            unsigned int index = face.mIndices[j];
            outData.push_back(mesh->mVertices[index].x);
            outData.push_back(mesh->mVertices[index].y);
            outData.push_back(mesh->mVertices[index].z);
            if (mesh->HasNormals()) {
                outData.push_back(mesh->mNormals[index].x);
                outData.push_back(mesh->mNormals[index].y);
                outData.push_back(mesh->mNormals[index].z);
            }
            else {
                outData.push_back(0.0f); outData.push_back(1.0f); outData.push_back(0.0f);
            }
        }
    }
    outCount = mesh->mNumFaces * 3;
    return true;
}

// Vertex Shader
const char* vertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
out vec3 Normal;
out vec3 FragPos;
uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
void main() {
    FragPos = vec3(model * vec4(aPos, 1.0));
    Normal = mat3(transpose(inverse(model))) * aNormal;  
    gl_Position = projection * view * vec4(FragPos, 1.0);
}
)";

// Fragment Shader
const char* fragmentShaderSource = R"(
#version 330 core
out vec4 FragColor;
in vec3 Normal;
in vec3 FragPos;

uniform vec3 lightPos; 
uniform vec3 viewPos; 
uniform vec3 lightColor;
uniform vec3 objectColor;
uniform float ambientStrength;
uniform float specularStrength; 
uniform float shininess;        
uniform float roughness;        
uniform float metalness;        
uniform int renderMode; 

const float PI = 3.14159265359;

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float nom   = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;
    return nom / max(denom, 0.001);
}
float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = (roughness + 1.0);
    float k = (r*r) / 8.0;
    float nom   = NdotV;
    float denom = NdotV * (1.0 - k) + k;
    return nom / max(denom, 0.001);
}
float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    float ggx2 = GeometrySchlickGGX(NdotV, roughness);
    float ggx1 = GeometrySchlickGGX(NdotL, roughness);
    return ggx1 * ggx2;
}
vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

void main() {
    vec3 norm = normalize(Normal);
    vec3 lightDir = normalize(lightPos - FragPos);
    vec3 viewDir = normalize(viewPos - FragPos);
    vec3 result = vec3(0.0);

    if (renderMode == 1) { // Phong
        vec3 ambient = ambientStrength * lightColor;
        float diff = max(dot(norm, lightDir), 0.0);
        vec3 diffuse = diff * lightColor;
        vec3 reflectDir = reflect(-lightDir, norm);  
        float spec = pow(max(dot(viewDir, reflectDir), 0.0), shininess);
        vec3 specular = specularStrength * spec * lightColor; 
        result = (ambient + diffuse) * objectColor + specular;
    }
    else if (renderMode == 2) { // Cook-Torrance
        vec3 albedo = objectColor; 
        vec3 F0 = vec3(0.04); 
        F0 = mix(F0, albedo, metalness);
        vec3 H = normalize(viewDir + lightDir);
        float NDF = DistributionGGX(norm, H, roughness);   
        float G   = GeometrySmith(norm, viewDir, lightDir, roughness);      
        vec3 F    = fresnelSchlick(max(dot(H, viewDir), 0.0), F0);
        vec3 numerator    = NDF * G * F; 
        float denominator = 4.0 * max(dot(norm, viewDir), 0.0) * max(dot(norm, lightDir), 0.0) + 0.0001;
        vec3 specular = numerator / denominator;
        vec3 kS = F;
        vec3 kD = vec3(1.0) - kS;
        kD *= 1.0 - metalness; 
        float NdotL = max(dot(norm, lightDir), 0.0);
        result = (kD * albedo / PI + specular) * lightColor * NdotL * 3.0; 
        result += (0.03 * albedo); 
    }
    else if (renderMode == 3) { // Toon
        float intensity = dot(norm, lightDir);
        float lightInt;
        if (intensity > 0.95) lightInt = 1.0;
        else if (intensity > 0.5) lightInt = 0.7;
        else if (intensity > 0.25) lightInt = 0.35;
        else lightInt = 0.1;
        vec3 toonColor = objectColor * lightInt;
        vec3 reflectDir = reflect(-lightDir, norm);
        float spec = pow(max(dot(viewDir, reflectDir), 0.0), shininess);
        float specInt = (spec > 0.5) ? 1.0 : 0.0;
        vec3 toonSpec = vec3(1.0) * specInt * specularStrength;
        result = toonColor + toonSpec;
    }
    result = result / (result + vec3(1.0));
    result = pow(result, vec3(1.0/2.2)); 
    FragColor = vec4(result, 1.0);
}
)";

void compileShaders() {
    unsigned int vertexShader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertexShader, 1, &vertexShaderSource, NULL);
    glCompileShader(vertexShader);
    int success;
    glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &success);
    if (!success) std::cout << "VS Error" << std::endl;

    unsigned int fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragmentShader, 1, &fragmentShaderSource, NULL);
    glCompileShader(fragmentShader);
    glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &success);
    if (!success) std::cout << "FS Error" << std::endl;

    shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
}

void init() {
    glEnable(GL_DEPTH_TEST);
    compileShaders();
    initGUI(); // Initialize slider configuration

    std::vector<float> monkeyData;
    if (!loadModel("monkeyhead.dae", monkeyData, monkeyVertexCount)) {
        std::cout << "Model Load Failed!" << std::endl;
    }

    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, monkeyData.size() * sizeof(float), monkeyData.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
}

// Keyboard: Only pause function remains
void keyboard(unsigned char key, int x, int y) {
    if (key == ' ') {
        g_isPaused = !g_isPaused;
    }
}

void display() {
    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Render 3D scene
    glUseProgram(shaderProgram);

    glm::vec3 cameraPos = glm::vec3(0.0f, 0.0f, 5.0f);
    glm::mat4 view = glm::lookAt(cameraPos, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 projection = glm::perspective(glm::radians(45.0f), (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.1f, 100.0f);

    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "view"), 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
    glUniform3f(glGetUniformLocation(shaderProgram, "lightPos"), 2.0f, 5.0f, 5.0f);
    glUniform3f(glGetUniformLocation(shaderProgram, "viewPos"), cameraPos.x, cameraPos.y, cameraPos.z);
    glUniform3f(glGetUniformLocation(shaderProgram, "lightColor"), 1.0f, 1.0f, 1.0f);
    glUniform3f(glGetUniformLocation(shaderProgram, "objectColor"), 0.5f, 0.5f, 0.5f);
    glUniform1f(glGetUniformLocation(shaderProgram, "ambientStrength"), 0.1f);

    // Pass parameters controlled by sliders
    glUniform1f(glGetUniformLocation(shaderProgram, "specularStrength"), g_specularStr);
    glUniform1f(glGetUniformLocation(shaderProgram, "shininess"), g_shininess);
    glUniform1f(glGetUniformLocation(shaderProgram, "roughness"), g_roughness);
    glUniform1f(glGetUniformLocation(shaderProgram, "metalness"), g_metalness);

    unsigned int modeLoc = glGetUniformLocation(shaderProgram, "renderMode");
    unsigned int modelLoc = glGetUniformLocation(shaderProgram, "model");

    float currentFrameTime = glutGet(GLUT_ELAPSED_TIME) / 1000.0f;
    float deltaTime = currentFrameTime - g_lastFrameTime;
    g_lastFrameTime = currentFrameTime;
    if (!g_isPaused) g_animTime += deltaTime;

    float timeValue = g_animTime;
    float scaleFactor = 0.5f;

    glBindVertexArray(VAO);

    // Phong
    glUniform1i(modeLoc, 1);
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, glm::vec3(-1.5f, 0.0f, 0.0f));
    model = glm::rotate(model, timeValue, glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::scale(model, glm::vec3(scaleFactor));
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(model));
    glDrawArrays(GL_TRIANGLES, 0, monkeyVertexCount);

    // Cook-Torrance
    glUniform1i(modeLoc, 2);
    model = glm::mat4(1.0f);
    model = glm::translate(model, glm::vec3(0.0f, 0.0f, 0.0f));
    model = glm::rotate(model, timeValue, glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::scale(model, glm::vec3(scaleFactor));
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(model));
    glDrawArrays(GL_TRIANGLES, 0, monkeyVertexCount);

    // Toon
    glUniform1i(modeLoc, 3);
    model = glm::mat4(1.0f);
    model = glm::translate(model, glm::vec3(1.5f, 0.0f, 0.0f));
    model = glm::rotate(model, timeValue, glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::scale(model, glm::vec3(scaleFactor));
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(model));
    glDrawArrays(GL_TRIANGLES, 0, monkeyVertexCount);

    // Draw 2D GUI
    drawGUI();

    glutSwapBuffers();
}

void timer(int value) {
    glutPostRedisplay();
    glutTimerFunc(16, timer, 0);
}

void reshape(int w, int h) {
    SCR_WIDTH = w;
    SCR_HEIGHT = h;
    glViewport(0, 0, w, h);
}

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH);
    glutInitWindowSize(SCR_WIDTH, SCR_HEIGHT);
    glutCreateWindow("CS7GV3 - Assignment 1");

    if (GLEW_OK != glewInit()) return -1;

    init();
    g_lastFrameTime = glutGet(GLUT_ELAPSED_TIME) / 1000.0f;

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    // Register mouse callbacks
    glutMouseFunc(mouseCallback);
    glutMotionFunc(motionCallback);
    glutTimerFunc(0, timer, 0);

    std::cout << "=== UI MODE ===" << std::endl;
    std::cout << "Use Mouse to drag sliders on top-left." << std::endl;
    std::cout << "Spacebar to Pause." << std::endl;

    glutMainLoop();
    return 0;
}