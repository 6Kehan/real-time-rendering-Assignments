#include <GL/glew.h>    
#include <GLFW/glfw3.h> 

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h> 

#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>

const unsigned int SCR_WIDTH = 2048;
const unsigned int SCR_HEIGHT = 1152;

unsigned int skyboxVAO, skyboxVBO, skyboxTexture, skyboxProgram, reflectionProgram;
unsigned int model1VAO, model1VBO, model1EBO, model1IndexCount;
unsigned int model2VAO, model2VBO, model2EBO, model2IndexCount;

// Rendering state
int renderMode = 4;
bool isPaused = false;
bool showSecondModel = false;
float objectRotation = 0.0f;

// Optical parameters
float valIOR = 1.52f;
float valFresnelPower = 5.0f;
float valDispR = 0.01f;
float valDispG = 0.00f;
float valDispB = 0.02f;

// Camera settings
glm::vec3 cameraPos = glm::vec3(0.0f, 0.0f, 5.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);

float deltaTime = 0.0f;
float lastFrame = 0.0f;

// Input state
bool firstMouse = true;
float lastX = SCR_WIDTH / 2.0f;
float lastY = SCR_HEIGHT / 2.0f;
float yaw = -90.0f;
float pitch = 0.0f;
bool mouseLocked = false;

void processInput(GLFWwindow* window);
void mouse_callback(GLFWwindow* window, double xpos, double ypos);
void InitSkybox();
void LoadModel(const std::string& path, unsigned int& vao, unsigned int& vbo, unsigned int& ebo, unsigned int& idxCount);
unsigned int LoadShader(const char* vPath, const char* fPath);

int main()
{
    // Setup Window
    if (!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "CS7GV3 - Assignment 2", NULL, NULL);
    if (!window) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    // Setup OpenGL Loader
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) return -1;

    // Setup ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.FontGlobalScale = 1.5f;
    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    glEnable(GL_DEPTH_TEST);
    glfwSetCursorPosCallback(window, mouse_callback);

    // Load Resources
    skyboxProgram = LoadShader("RTR_Assignment2.vert", "RTR_Assignment2.frag");
    reflectionProgram = LoadShader("reflection.vert", "transmittance.frag");

    InitSkybox();
    LoadModel("monkeyhead.dae", model1VAO, model1VBO, model1EBO, model1IndexCount);
    LoadModel("teapot.obj", model2VAO, model2VBO, model2EBO, model2IndexCount);

    // Render Loop
    while (!glfwWindowShouldClose(window))
    {
        float currentFrame = (float)glfwGetTime();
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);
        if (!isPaused) objectRotation += deltaTime;

        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // Start UI Frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);
        glm::mat4 projection = glm::perspective(glm::radians(45.0f), (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.1f, 100.0f);

        //Draw Main Object
        glUseProgram(reflectionProgram);

        glm::mat4 model = glm::mat4(1.0f);
        model = glm::rotate(model, objectRotation * 0.5f, glm::vec3(0.0f, 1.0f, 0.0f));
        if (showSecondModel) {
            model = glm::scale(model, glm::vec3(1.3f));
        }

        glUniformMatrix4fv(glGetUniformLocation(reflectionProgram, "model"), 1, GL_FALSE, glm::value_ptr(model));
        glUniformMatrix4fv(glGetUniformLocation(reflectionProgram, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(reflectionProgram, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glUniform3fv(glGetUniformLocation(reflectionProgram, "cameraPos"), 1, glm::value_ptr(cameraPos));

        // Update Shader Params
        glUniform1i(glGetUniformLocation(reflectionProgram, "mode"), renderMode);
        glUniform1f(glGetUniformLocation(reflectionProgram, "uIOR"), valIOR);
        glUniform1f(glGetUniformLocation(reflectionProgram, "uFresnelPower"), valFresnelPower);
        glUniform3f(glGetUniformLocation(reflectionProgram, "uDispersionRGB"), valDispR, valDispG, valDispB);

        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, skyboxTexture);
        glUniform1i(glGetUniformLocation(reflectionProgram, "skyboxMap"), 0);

        if (showSecondModel) {
            glBindVertexArray(model2VAO);
            glDrawElements(GL_TRIANGLES, model2IndexCount, GL_UNSIGNED_INT, 0);
        }
        else {
            glBindVertexArray(model1VAO);
            glDrawElements(GL_TRIANGLES, model1IndexCount, GL_UNSIGNED_INT, 0);
        }

        //Draw Skybox
        glDepthFunc(GL_LEQUAL);
        glUseProgram(skyboxProgram);

        glm::mat4 skyView = glm::mat4(glm::mat3(view)); // Remove translation
        glUniformMatrix4fv(glGetUniformLocation(skyboxProgram, "view"), 1, GL_FALSE, glm::value_ptr(skyView));
        glUniformMatrix4fv(glGetUniformLocation(skyboxProgram, "projection"), 1, GL_FALSE, glm::value_ptr(projection));

        glBindVertexArray(skyboxVAO);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, skyboxTexture);
        glDrawArrays(GL_TRIANGLES, 0, 36);
        glBindVertexArray(0);
        glDepthFunc(GL_LESS);

        //Draw UI
        glBindVertexArray(0);
        glUseProgram(0);

        ImGui::Begin("Rendering Settings");

        if (ImGui::Button("Switch Model (M)")) showSecondModel = !showSecondModel;
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0, 1, 1, 1), showSecondModel ? "Teapot" : "Monkey");

        ImGui::Separator();
        ImGui::Text("Render Mode:");

        const char* modeItems[] = { "1. Reflection", "2. Refraction", "3. Fresnel Mix", "4. Dispersion" };
        int currentItem = renderMode - 1;
        if (ImGui::Combo("##mode", &currentItem, modeItems, IM_ARRAYSIZE(modeItems))) {
            renderMode = currentItem + 1;
        }

        ImGui::Separator();

        // Conditional UI Rendering
        if (renderMode == 1) {
            ImGui::TextDisabled("Pure Reflection - No params");
        }
        else if (renderMode == 2) {
            ImGui::SliderFloat("IOR", &valIOR, 1.0f, 3.0f);
        }
        else if (renderMode == 3) {
            ImGui::SliderFloat("IOR", &valIOR, 1.0f, 3.0f);
            ImGui::SliderFloat("Fresnel", &valFresnelPower, 0.0f, 10.0f);
        }
        else if (renderMode == 4) {
            ImGui::SliderFloat("IOR", &valIOR, 1.0f, 3.0f);
            ImGui::SliderFloat("Fresnel", &valFresnelPower, 0.0f, 10.0f);

            ImGui::Separator();
            ImGui::Text("Dispersion Controls (RGB):");
            ImGui::SliderFloat("Red Offset", &valDispR, 0.0f, 0.1f);
            ImGui::SliderFloat("Green Offset", &valDispG, 0.0f, 0.1f);
            ImGui::SliderFloat("Blue Offset", &valDispB, 0.0f, 0.1f);
        }

        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), mouseLocked ? "[Right Click] to Unlock Mouse" : "[Right Click] to Lock Mouse");

        ImGui::End();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwTerminate();
    return 0;
}

void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    // Toggle Model
    static bool mPressed = false;
    if (glfwGetKey(window, GLFW_KEY_M) == GLFW_PRESS) {
        if (!mPressed) { showSecondModel = !showSecondModel; mPressed = true; }
    }
    else { mPressed = false; }

    // Toggle Pause
    static bool spacePressed = false;
    if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS) {
        if (!spacePressed) { isPaused = !isPaused; spacePressed = true; }
    }
    else { spacePressed = false; }

    // Toggle Mouse Lock
    static bool mouseBtnPressed = false;
    if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) {
        if (!mouseBtnPressed) {
            mouseLocked = !mouseLocked;
            if (mouseLocked) glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            else glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            firstMouse = true;
            mouseBtnPressed = true;
        }
    }
    else { mouseBtnPressed = false; }

    // Camera Movement
    if (mouseLocked) {
        float cameraSpeed = 2.5f * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) cameraPos += cameraSpeed * cameraFront;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) cameraPos -= cameraSpeed * cameraFront;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) cameraPos -= glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) cameraPos += glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
    }
}

void mouse_callback(GLFWwindow* window, double xposIn, double yposIn)
{
    // Forward input to ImGui
    ImGui_ImplGlfw_CursorPosCallback(window, xposIn, yposIn);

    if (!mouseLocked) return;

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

void InitSkybox() {
    float skyboxVertices[] = {
        -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f, 1.0f, -1.0f, -1.0f,
        1.0f, -1.0f, -1.0f, 1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f,
        1.0f, -1.0f, -1.0f, 1.0f, -1.0f,  1.0f, 1.0f,  1.0f,  1.0f,
        1.0f,  1.0f,  1.0f, 1.0f,  1.0f, -1.0f, 1.0f, -1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f, 1.0f,  1.0f,  1.0f,
        1.0f,  1.0f,  1.0f, 1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,
        -1.0f,  1.0f, -1.0f, 1.0f,  1.0f, -1.0f, 1.0f,  1.0f,  1.0f,
        1.0f,  1.0f,  1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, 1.0f, -1.0f, -1.0f,
        1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, 1.0f, -1.0f,  1.0f
    };

    glGenVertexArrays(1, &skyboxVAO);
    glGenBuffers(1, &skyboxVBO);
    glBindVertexArray(skyboxVAO);
    glBindBuffer(GL_ARRAY_BUFFER, skyboxVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(skyboxVertices), &skyboxVertices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);

    stbi_set_flip_vertically_on_load(true);
    int w, h, c;
    float* data = stbi_loadf("mirrored_hall_4k.hdr", &w, &h, &c, 0);
    if (data) {
        glGenTextures(1, &skyboxTexture);
        glBindTexture(GL_TEXTURE_2D, skyboxTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, w, h, 0, GL_RGB, GL_FLOAT, data);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        stbi_image_free(data);
    }
    else {
        std::cout << "Failed to load HDR texture" << std::endl;
    }
}

unsigned int LoadShader(const char* vPath, const char* fPath) {
    std::string vCode, fCode;
    std::ifstream vFile, fFile;

    vFile.exceptions(std::ifstream::failbit | std::ifstream::badbit);
    fFile.exceptions(std::ifstream::failbit | std::ifstream::badbit);

    try {
        vFile.open(vPath);
        fFile.open(fPath);
        std::stringstream vS, fS;
        vS << vFile.rdbuf();
        fS << fFile.rdbuf();
        vFile.close();
        fFile.close();
        vCode = vS.str();
        fCode = fS.str();
    }
    catch (...) {
        std::cout << "ERROR::SHADER::FILE_NOT_SUCCESFULLY_READ" << std::endl;
    }

    const char* vC = vCode.c_str();
    const char* fC = fCode.c_str();
    unsigned int v, f, id;

    v = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(v, 1, &vC, NULL);
    glCompileShader(v);

    f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(f, 1, &fC, NULL);
    glCompileShader(f);

    id = glCreateProgram();
    glAttachShader(id, v);
    glAttachShader(id, f);
    glLinkProgram(id);

    glDeleteShader(v);
    glDeleteShader(f);
    return id;
}

void LoadModel(const std::string& path, unsigned int& vao, unsigned int& vbo, unsigned int& ebo, unsigned int& idxCount) {
    Assimp::Importer importer;
    // Pre-transform vertices to simplify shader logic
    const aiScene* scene = importer.ReadFile(path, aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_GenNormals | aiProcess_PreTransformVertices | aiProcess_OptimizeMeshes);

    if (!scene || !scene->mRootNode) {
        std::cout << "ERROR::ASSIMP: " << importer.GetErrorString() << std::endl;
        return;
    }

    aiMesh* mesh = scene->mMeshes[0];
    std::vector<float> verts;
    std::vector<unsigned int> inds;

    for (unsigned int i = 0; i < mesh->mNumVertices; i++) {
        verts.push_back(mesh->mVertices[i].x);
        verts.push_back(mesh->mVertices[i].y);
        verts.push_back(mesh->mVertices[i].z);
        if (mesh->HasNormals()) {
            verts.push_back(mesh->mNormals[i].x);
            verts.push_back(mesh->mNormals[i].y);
            verts.push_back(mesh->mNormals[i].z);
        }
        else {
            verts.push_back(0); verts.push_back(0); verts.push_back(0);
        }
    }

    for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
        for (unsigned int j = 0; j < mesh->mFaces[i].mNumIndices; j++)
            inds.push_back(mesh->mFaces[i].mIndices[j]);
    }

    idxCount = inds.size();

    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);

    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), &verts[0], GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, inds.size() * sizeof(unsigned int), &inds[0], GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));

    glBindVertexArray(0);
    std::cout << "Loaded Model: " << path << std::endl;
}