#include <iostream>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <stb/stb_image.h>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <string>
#include <algorithm>
#include <cmath>
#include <array>
#include <limits>
#include "Sound.h"

const unsigned int SCR_WIDTH = 1920;
const unsigned int SCR_HEIGHT = 1080;

// Camera state (free/fly camera with gravity/jump)
glm::vec3 cameraPos = glm::vec3(0.0f, 2.0f, 5.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);

float yaw = -90.0f;
float pitch = 0.0f;
float lastX = SCR_WIDTH / 2.0f;
float lastY = SCR_HEIGHT / 2.0f;
bool firstMouse = true;
float fov = 45.0f;

float deltaTime = 0.0f;
float lastFrame = 0.0f;

// physics
bool onGround = false;
float verticalVel = 0.0f;
const float gravity = -9.8f;
const float eyeHeight = 0.6f;

// interaction helpers
static bool prevLeftMouse = false;
static bool prevRightMouse = false;

// new toggles
bool rotateCubes = true;   // R toggles this
bool showGrid = true;      // E toggles this
static bool prevRKey = false;
static bool prevEKey = false;

// hotbar / inventory
int selectedSlot = 0; // 0..2
static bool prevKey1 = false;
static bool prevKey2 = false;
static bool prevKey3 = false;

// forward
void framebuffer_size_callback(GLFWwindow* window, int width, int height)
{
    glViewport(0, 0, width, height);
}

void processInput(GLFWwindow* window, float dt)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    float baseSpeed = 5.0f;
    bool sprint = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
    float speed = baseSpeed * (sprint ? 2.0f : 1.0f);
    float cameraSpeed = speed * dt;

    glm::vec3 forwardNoY = glm::normalize(glm::vec3(cameraFront.x, 0.0f, cameraFront.z));
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) cameraPos += cameraSpeed * forwardNoY;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) cameraPos -= cameraSpeed * forwardNoY;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) cameraPos -= glm::normalize(glm::cross(forwardNoY, cameraUp)) * cameraSpeed;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) cameraPos += glm::normalize(glm::cross(forwardNoY, cameraUp)) * cameraSpeed;

    if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS && onGround)
    {
        verticalVel = 5.2f;
        onGround = false;
    }
    if (glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS && !onGround)
    {
        cameraPos -= cameraUp * cameraSpeed;
    }
}

void mouse_callback(GLFWwindow* window, double xpos, double ypos)
{
    if (firstMouse)
    {
        lastX = (float)xpos;
        lastY = (float)ypos;
        firstMouse = false;
    }

    float xoffset = (float)xpos - lastX;
    float yoffset = lastY - (float)ypos;
    lastX = (float)xpos;
    lastY = (float)ypos;

    const float sensitivity = 0.1f;
    xoffset *= sensitivity;
    yoffset *= sensitivity;

    yaw += xoffset;
    pitch += yoffset;

    if (pitch > 89.0f)  pitch = 89.0f;
    if (pitch < -89.0f) pitch = -89.0f;

    glm::vec3 front;
    front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    front.y = sin(glm::radians(pitch));
    front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

void scroll_callback(GLFWwindow* window, double xoffset, double yoffset)
{
    fov -= (float)yoffset;
    if (fov < 1.0f)  fov = 1.0f;
    if (fov > 90.0f) fov = 90.0f;
}

unsigned int compileShader(unsigned int type, const char* source)
{
    unsigned int shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);

    int success;
    char infoLog[512];
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        glGetShaderInfoLog(shader, 512, NULL, infoLog);
        std::cout << "Shader error:\n" << infoLog << std::endl;
    }
    return shader;
}

unsigned int loadTexture(const char* path)
{
    stbi_set_flip_vertically_on_load(true);
    int width, height, nrChannels;
    unsigned char* data = stbi_load(path, &width, &height, &nrChannels, STBI_rgb_alpha);
    if (!data)
    {
        std::cout << "Failed to load texture: " << path << std::endl;
        return 0;
    }

    unsigned int textureID;
    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_2D, textureID);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);

    // nearest for pixel-art
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    stbi_image_free(data);
    return textureID;
}

// helper - full per-face cube push (accurate UVs)
static void pushCubeFaces(std::vector<float>& out,
    const glm::vec3& min, const glm::vec3& max,
    const std::array<glm::vec2, 6>& uv00, const std::array<glm::vec2, 6>& uv11)
{
    // faces order: Front, Back, Left, Right, Top, Bottom
    glm::vec3 v000(min.x, min.y, min.z), v001(min.x, min.y, max.z), v010(min.x, max.y, min.z), v011(min.x, max.y, max.z);
    glm::vec3 v100(max.x, min.y, min.z), v101(max.x, min.y, max.z), v110(max.x, max.y, min.z), v111(max.x, max.y, max.z);

    auto pushTri = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
        const glm::vec2& ua, const glm::vec2& ub, const glm::vec2& uc)
        {
            out.push_back(a.x); out.push_back(a.y); out.push_back(a.z); out.push_back(ua.x); out.push_back(ua.y);
            out.push_back(b.x); out.push_back(b.y); out.push_back(b.z); out.push_back(ub.x); out.push_back(ub.y);
            out.push_back(c.x); out.push_back(c.y); out.push_back(c.z); out.push_back(uc.x); out.push_back(uc.y);
        };

    auto uvRect = [&](int fi)->std::array<glm::vec2, 4> {
        glm::vec2 a = uv00[fi];
        glm::vec2 b = uv11[fi];
        // bottom-left, bottom-right, top-left, top-right
        return { glm::vec2(a.x,a.y), glm::vec2(b.x,a.y), glm::vec2(a.x,b.y), glm::vec2(b.x,b.y) };
        };

    // Front (v101,v001,v011 / v101,v011,v111)
    {
        auto u = uvRect(0);
        pushTri(v101, v001, v011, u[3], u[2], u[1]);
        pushTri(v101, v011, v111, u[3], u[1], u[0]);
    }
    // Back (v100,v110,v010 / v100,v010,v000)
    {
        auto u = uvRect(1);
        pushTri(v100, v110, v010, u[3], u[2], u[1]);
        pushTri(v100, v010, v000, u[3], u[1], u[0]);
    }
    // Left (v000,v010,v011 / v000,v011,v001)
    {
        auto u = uvRect(2);
        pushTri(v000, v010, v011, u[3], u[2], u[1]);
        pushTri(v000, v011, v001, u[3], u[1], u[0]);
    }
    // Right (v100,v101,v111 / v100,v111,v110)
    {
        auto u = uvRect(3);
        pushTri(v100, v101, v111, u[3], u[2], u[1]);
        pushTri(v100, v111, v110, u[3], u[1], u[0]);
    }
    // Top (v110,v111,v011 / v110,v011,v010)
    {
        auto u = uvRect(4);
        pushTri(v110, v111, v011, u[3], u[2], u[1]);
        pushTri(v110, v011, v010, u[3], u[1], u[0]);
    }
    // Bottom (v100,v000,v001 / v100,v001,v101)
    {
        auto u = uvRect(5);
        pushTri(v100, v000, v001, u[3], u[2], u[1]);
        pushTri(v100, v001, v101, u[3], u[1], u[0]);
    }
}

// normalized UV helper for 64x64 slim skin (STB flips image on load)
static std::pair<glm::vec2, glm::vec2> uvRectPixels(int x, int y, int w, int h)
{
    const float TW = 64.0f, TH = 64.0f;
    // stbi_set_flip_vertically_on_load(true) was called -> texture is flipped vertically already.
    glm::vec2 a((float)x / TW, (float)y / TH);
    glm::vec2 b((float)(x + w) / TW, (float)(y + h) / TH);
    return { a,b };
}

// Raycast helper - returns index of first cube hit within maxDistance or -1 if none.
// Assumes cubes are unit cubes centered at positions in 'cubes' and aligned with axes.
static int RaycastHit(const glm::vec3& origin, const glm::vec3& dir, const std::vector<glm::vec3>& cubes, float maxDistance)
{
    float bestT = std::numeric_limits<float>::infinity();
    int bestIndex = -1;

    for (size_t i = 0; i < cubes.size(); ++i)
    {
        glm::vec3 center = cubes[i];
        glm::vec3 boxMin = center - glm::vec3(0.5f);
        glm::vec3 boxMax = center + glm::vec3(0.5f);

        float tMin = -std::numeric_limits<float>::infinity();
        float tMax = std::numeric_limits<float>::infinity();

        // X axis
        if (std::fabs(dir.x) < 1e-8f) {
            if (origin.x < boxMin.x || origin.x > boxMax.x) continue;
        }
        else {
            float inv = 1.0f / dir.x;
            float t1 = (boxMin.x - origin.x) * inv;
            float t2 = (boxMax.x - origin.x) * inv;
            if (t1 > t2) std::swap(t1, t2);
            tMin = std::max(tMin, t1);
            tMax = std::min(tMax, t2);
            if (tMin > tMax) continue;
        }

        // Y axis
        if (std::fabs(dir.y) < 1e-8f) {
            if (origin.y < boxMin.y || origin.y > boxMax.y) continue;
        }
        else {
            float inv = 1.0f / dir.y;
            float t1 = (boxMin.y - origin.y) * inv;
            float t2 = (boxMax.y - origin.y) * inv;
            if (t1 > t2) std::swap(t1, t2);
            tMin = std::max(tMin, t1);
            tMax = std::min(tMax, t2);
            if (tMin > tMax) continue;
        }

        // Z axis
        if (std::fabs(dir.z) < 1e-8f) {
            if (origin.z < boxMin.z || origin.z > boxMax.z) continue;
        }
        else {
            float inv = 1.0f / dir.z;
            float t1 = (boxMin.z - origin.z) * inv;
            float t2 = (boxMax.z - origin.z) * inv;
            if (t1 > t2) std::swap(t1, t2);
            tMin = std::max(tMin, t1);
            tMax = std::min(tMax, t2);
            if (tMin > tMax) continue;
        }

        // intersection interval [tMin, tMax] exists
        if (tMax < 0.0f) continue; // box is behind origin

        float tHit = (tMin >= 0.0f) ? tMin : 0.0f; // if inside box, treat as hit at t=0
        if (tHit <= maxDistance && tHit < bestT) {
            bestT = tHit;
            bestIndex = (int)i;
        }
    }

    return bestIndex;
}

int main()
{
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWmonitor* primaryMonitor = glfwGetPrimaryMonitor();
    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Diagonal Rotating Textured Cube", primaryMonitor, NULL);
    if (!window) { std::cout << "Failed to create GLFW window\n"; glfwTerminate(); return -1; }

    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) { std::cout << "Failed to init GLAD\n"; return -1; }

    glEnable(GL_DEPTH_TEST);

    // Cube vertices (position + tex coords + face id)
    // face id mapping (per original face order):
    // 0 = back, 1 = front, 2 = left, 3 = right, 4 = bottom, 5 = top
    float vertices[] = {
        // positions          // tex coords // face
        -0.5f,-0.5f,-0.5f, 0.0f,0.0f, 0.0f,
         0.5f,-0.5f,-0.5f, 1.0f,0.0f, 0.0f,
         0.5f, 0.5f,-0.5f, 1.0f,1.0f, 0.0f,
         0.5f, 0.5f,-0.5f, 1.0f,1.0f, 0.0f,
        -0.5f, 0.5f,-0.5f, 0.0f,1.0f, 0.0f,
        -0.5f,-0.5f,-0.5f, 0.0f,0.0f, 0.0f,

        -0.5f,-0.5f, 0.5f, 0.0f,0.0f, 1.0f,
         0.5f,-0.5f, 0.5f, 1.0f,0.0f, 1.0f,
         0.5f, 0.5f, 0.5f, 1.0f,1.0f, 1.0f,
         0.5f, 0.5f, 0.5f, 1.0f,1.0f, 1.0f,
        -0.5f, 0.5f, 0.5f, 0.0f,1.0f, 1.0f,
        -0.5f,-0.5f, 0.5f, 0.0f,0.0f, 1.0f,

        -0.5f, 0.5f, 0.5f, 1.0f,0.0f, 2.0f,
        -0.5f, 0.5f,-0.5f, 1.0f,1.0f, 2.0f,
        -0.5f,-0.5f,-0.5f, 0.0f,1.0f, 2.0f,
        -0.5f,-0.5f,-0.5f, 0.0f,1.0f, 2.0f,
        -0.5f,-0.5f, 0.5f, 0.0f,0.0f, 2.0f,
        -0.5f, 0.5f, 0.5f, 1.0f,0.0f, 2.0f,

         0.5f, 0.5f, 0.5f, 1.0f,0.0f, 3.0f,
         0.5f, 0.5f,-0.5f, 1.0f,1.0f, 3.0f,
         0.5f,-0.5f,-0.5f, 0.0f,1.0f, 3.0f,
         0.5f,-0.5f,-0.5f, 0.0f,1.0f, 3.0f,
         0.5f,-0.5f, 0.5f, 0.0f,0.0f, 3.0f,
         0.5f, 0.5f, 0.5f, 1.0f,0.0f, 3.0f,

        -0.5f,-0.5f,-0.5f, 0.0f,1.0f, 4.0f,
         0.5f,-0.5f,-0.5f, 1.0f,1.0f, 4.0f,
         0.5f,-0.5f, 0.5f, 1.0f,0.0f, 4.0f,
         0.5f,-0.5f, 0.5f, 1.0f,0.0f, 4.0f,
        -0.5f,-0.5f, 0.5f, 0.0f,0.0f, 4.0f,
        -0.5f,-0.5f,-0.5f, 0.0f,1.0f, 4.0f,

        // Top face - flipped V to correct grass-top orientation
        -0.5f, 0.5f,-0.5f, 0.0f,0.0f, 5.0f,
         0.5f, 0.5f,-0.5f, 1.0f,0.0f, 5.0f,
         0.5f, 0.5f, 0.5f, 1.0f,1.0f, 5.0f,
         0.5f, 0.5f, 0.5f, 1.0f,1.0f, 5.0f,
        -0.5f, 0.5f, 0.5f, 0.0f,1.0f, 5.0f,
        -0.5f, 0.5f,-0.5f, 0.0f,0.0f, 5.0f
    };

    const char* vertexShaderSource = R"(
        #version 330 core
        layout (location = 0) in vec3 aPos;
        layout (location = 1) in vec2 aTexCoord;
        layout (location = 2) in float aFace;

        out vec2 TexCoord;
        flat out int FaceID;

        uniform mat4 model;
        uniform mat4 view;
        uniform mat4 projection;

        void main()
        {
            gl_Position = projection * view * model * vec4(aPos, 1.0);
            TexCoord = aTexCoord;
            FaceID = int(aFace);
        }
    )";

    const char* fragmentShaderSource = R"(
        #version 330 core
        out vec4 FragColor;
        in vec2 TexCoord;
        flat in int FaceID;

        uniform sampler2D textureTop;    // unit 0
        uniform sampler2D textureSide;   // unit 1
        uniform sampler2D textureBottom; // unit 2

        void main()
        {
            // choose texture based on face ID:
            // top (5) -> textureTop
            // bottom (4) -> textureBottom
            // others -> textureSide
            if (FaceID == 5)
                FragColor = texture(textureTop, TexCoord);
            else if (FaceID == 4)
                FragColor = texture(textureBottom, TexCoord);
            else
                FragColor = texture(textureSide, TexCoord);
        }
    )";

    const char* bgVertexSource = R"(
        #version 330 core
        layout (location = 0) in vec2 aPos;
        layout (location = 1) in vec2 aTex;

        out vec2 TexCoord;

        void main()
        {
            gl_Position = vec4(aPos, 0.0, 1.0);
            TexCoord = aTex;
        }
    )";

    const char* bgFragmentSource = R"(
        #version 330 core
        out vec4 FragColor;
        in vec2 TexCoord;
        uniform sampler2D bgTexture;
        void main()
        {
            FragColor = texture(bgTexture, TexCoord);
        }
    )";

    unsigned int vertexShader = compileShader(GL_VERTEX_SHADER, vertexShaderSource);
    unsigned int fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentShaderSource);
    unsigned int shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    unsigned int bgVert = compileShader(GL_VERTEX_SHADER, bgVertexSource);
    unsigned int bgFrag = compileShader(GL_FRAGMENT_SHADER, bgFragmentSource);
    unsigned int bgProgram = glCreateProgram();
    glAttachShader(bgProgram, bgVert);
    glAttachShader(bgProgram, bgFrag);
    glLinkProgram(bgProgram);
    glDeleteShader(bgVert);
    glDeleteShader(bgFrag);

    unsigned int VAO, VBO;
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);

    glBindVertexArray(VAO);

    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    // position
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    // texcoord
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    // face id
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(5 * sizeof(float)));
    glEnableVertexAttribArray(2);

    // Background quad (two triangles)
    float bgVertices[] = {
        // positions   // texcoords
        -1.0f,  1.0f,  0.0f, 1.0f,
        -1.0f, -1.0f,  0.0f, 0.0f,
         1.0f, -1.0f,  1.0f, 0.0f,

        -1.0f,  1.0f,  0.0f, 1.0f,
         1.0f, -1.0f,  1.0f, 0.0f,
         1.0f,  1.0f,  1.0f, 1.0f
    };

    unsigned int bgVAO, bgVBO;
    glGenVertexArrays(1, &bgVAO);
    glGenBuffers(1, &bgVBO);
    glBindVertexArray(bgVAO);
    glBindBuffer(GL_ARRAY_BUFFER, bgVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(bgVertices), bgVertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    // Load textures
    unsigned int texStone = loadTexture("stone.png");
    unsigned int texSand = loadTexture("sand.png");
    unsigned int texBG = loadTexture("bg.jpg"); // single dot texture for background

    // --- NEW: load bedrock texture ---
    unsigned int texBedrock = loadTexture("bedrock.png");

    // --- NEW: load skin texture (place the provided skin as skin.png in project) ---
    unsigned int texSkin = loadTexture("skin.png"); // required: add skin.png to working dir

    // --- NEW: simple skin shader (single sampler) ---
    const char* skinVertSrc = R"(
        #version 330 core
        layout(location = 0) in vec3 aPos;
        layout(location = 1) in vec2 aUV;
        uniform mat4 model;
        uniform mat4 view;
        uniform mat4 projection;
        out vec2 UV;
        void main() {
            gl_Position = projection * view * model * vec4(aPos, 1.0);
            UV = aUV;
        }
    )";
    const char* skinFragSrc = R"(
        #version 330 core
        in vec2 UV;
        out vec4 FragColor;
        uniform sampler2D skin;
        void main() {
            vec4 c = texture(skin, UV);
            // discard fully transparent pixels (for overlay possibilities)
            if (c.a < 0.01) discard;
            FragColor = c;
        }
    )";
    unsigned int skinVS = compileShader(GL_VERTEX_SHADER, skinVertSrc);
    unsigned int skinFS = compileShader(GL_FRAGMENT_SHADER, skinFragSrc);
    unsigned int skinProgram = glCreateProgram();
    glAttachShader(skinProgram, skinVS);
    glAttachShader(skinProgram, skinFS);
    glLinkProgram(skinProgram);
    glDeleteShader(skinVS);
    glDeleteShader(skinFS);

    // Prevent edge bleeding for block textures (fix grass-top offset/artifacts)
    glBindTexture(GL_TEXTURE_2D, texStone);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, texSand);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // clamp bedrock too
    glBindTexture(GL_TEXTURE_2D, texBedrock);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // restore binding to bg
    glBindTexture(GL_TEXTURE_2D, texBG);

    // configure shader texture units
    glUseProgram(shaderProgram);
    glUniform1i(glGetUniformLocation(shaderProgram, "textureTop"), 0);
    glUniform1i(glGetUniformLocation(shaderProgram, "textureSide"), 1);
    glUniform1i(glGetUniformLocation(shaderProgram, "textureBottom"), 2);

    glUseProgram(bgProgram);
    glUniform1i(glGetUniformLocation(bgProgram, "bgTexture"), 0);

    // set skin sampler
    glUseProgram(skinProgram);
    glUniform1i(glGetUniformLocation(skinProgram, "skin"), 0);

    // --- CROSSHAIR: small central quads using bgProgram + white 1x1 texture ---
    unsigned int whiteTex;
    glGenTextures(1, &whiteTex);
    glBindTexture(GL_TEXTURE_2D, whiteTex);
    unsigned char whitePixel[4] = { 255, 255, 255, 255 };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // two thin quads crossing in center
    float cxw = 0.006f; // half width of the thin bar
    float cxh = 0.03f;  // half height of the long bar
    float crossVertices[] = {
        // vertical bar (quad)
        -cxw,  cxh, 0.0f, 1.0f,
        -cxw, -cxh, 0.0f, 0.0f,
         cxw, -cxh, 1.0f, 0.0f,

        -cxw,  cxh, 0.0f, 1.0f,
         cxw, -cxh, 1.0f, 0.0f,
         cxw,  cxh, 1.0f, 1.0f,

         // horizontal bar (quad)
         -cxh,  cxw, 0.0f, 1.0f,
         -cxh, -cxw, 0.0f, 0.0f,
          cxh, -cxw, 1.0f, 0.0f,

         -cxh,  cxw, 0.0f, 1.0f,
          cxh, -cxw, 1.0f, 0.0f,
          cxh,  cxw, 1.0f, 1.0f
    };

    unsigned int crossVAO, crossVBO;
    glGenVertexArrays(1, &crossVAO);
    glGenBuffers(1, &crossVBO);
    glBindVertexArray(crossVAO);
    glBindBuffer(GL_ARRAY_BUFFER, crossVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(crossVertices), crossVertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    // --- GRID setup (lines on XZ plane) ---
    unsigned int gridVAO = 0, gridVBO = 0;
    std::vector<float> gridVertices;
    const int gridSize = 20; // +/- gridSize
    const float groundLevel = -1.0f;
    // each vertex layout: vec3 pos, vec2 texcoord (unused), float face (set to 4 -> bottom sampler)
    for (int x = -gridSize; x <= gridSize; ++x)
    {
        // line parallel Z: from z=-gridSize to z=gridSize at world x
        gridVertices.push_back((float)x); gridVertices.push_back(groundLevel); gridVertices.push_back((float)-gridSize);
        gridVertices.push_back(0.0f); gridVertices.push_back(0.0f); gridVertices.push_back(4.0f);

        gridVertices.push_back((float)x); gridVertices.push_back(groundLevel); gridVertices.push_back((float)gridSize);
        gridVertices.push_back(0.0f); gridVertices.push_back(0.0f); gridVertices.push_back(4.0f);
    }
    for (int z = -gridSize; z <= gridSize; ++z)
    {
        // line parallel X: from x=-gridSize to x=gridSize at world z
        gridVertices.push_back((float)-gridSize); gridVertices.push_back(groundLevel); gridVertices.push_back((float)z);
        gridVertices.push_back(0.0f); gridVertices.push_back(0.0f); gridVertices.push_back(4.0f);

        gridVertices.push_back((float)gridSize); gridVertices.push_back(groundLevel); gridVertices.push_back((float)z);
        gridVertices.push_back(0.0f); gridVertices.push_back(0.0f); gridVertices.push_back(4.0f);
    }
    glGenVertexArrays(1, &gridVAO);
    glGenBuffers(1, &gridVBO);
    glBindVertexArray(gridVAO);
    glBindBuffer(GL_ARRAY_BUFFER, gridVBO);
    glBufferData(GL_ARRAY_BUFFER, gridVertices.size() * sizeof(float), gridVertices.data(), GL_STATIC_DRAW);
    // position
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    // texcoord (unused)
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    // face id
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(5 * sizeof(float)));
    glEnableVertexAttribArray(2);
    GLsizei gridVertexCount = (GLsizei)(gridVertices.size() / 6);

    // --- PLAYER MODEL (slim) setup ---
    // We'll create a dynamic VBO/VAO that contains all cuboids (head, body, arms, legs).
    // Vertex layout: vec3 pos, vec2 uv
    unsigned int skinVAO = 0, skinVBO = 0;
    std::vector<float> skinVerts;

    // helper - push a cuboid with unified UVs per face (approximate mapping)
    auto pushCube = [&](glm::vec3 min, glm::vec3 max, glm::vec2 uv00, glm::vec2 uv11)
        {
            // six faces, each as two triangles. We'll map same uv rect to every face (approximate)
            // face vertex order chosen to match front/back/top/bottom/left/right - but mapping reuse is coarse.
            glm::vec3 v000 = glm::vec3(min.x, min.y, min.z);
            glm::vec3 v001 = glm::vec3(min.x, min.y, max.z);
            glm::vec3 v010 = glm::vec3(min.x, max.y, min.z);
            glm::vec3 v011 = glm::vec3(min.x, max.y, max.z);
            glm::vec3 v100 = glm::vec3(max.x, min.y, min.z);
            glm::vec3 v101 = glm::vec3(max.x, min.y, max.z);
            glm::vec3 v110 = glm::vec3(max.x, max.y, min.z);
            glm::vec3 v111 = glm::vec3(max.x, max.y, max.z);

            auto pushTri = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec2 ua, glm::vec2 ub, glm::vec2 uc)
                {
                    skinVerts.push_back(a.x); skinVerts.push_back(a.y); skinVerts.push_back(a.z); skinVerts.push_back(ua.x); skinVerts.push_back(ua.y);
                    skinVerts.push_back(b.x); skinVerts.push_back(b.y); skinVerts.push_back(b.z); skinVerts.push_back(ub.x); skinVerts.push_back(ub.y);
                    skinVerts.push_back(c.x); skinVerts.push_back(c.y); skinVerts.push_back(c.z); skinVerts.push_back(uc.x); skinVerts.push_back(uc.y);
                };

            // simple mapping: uv00 -> bottom-left, uv11 -> top-right
            glm::vec2 u00 = glm::vec2(uv00.x, uv00.y);
            glm::vec2 u10 = glm::vec2(uv11.x, uv00.y);
            glm::vec2 u01 = glm::vec2(uv00.x, uv11.y);
            glm::vec2 u11 = glm::vec2(uv11.x, uv11.y);

            // Front (v101,v001,v011) etc.
            pushTri(v101, v001, v011, u11, u01, u10);
            pushTri(v101, v011, v111, u11, u10, u11);

            // Back
            pushTri(v100, v110, v010, u11, u10, u01);
            pushTri(v100, v010, v000, u11, u01, u00);

            // Left
            pushTri(v000, v010, v011, u11, u10, u01);
            pushTri(v000, v011, v001, u11, u01, u00);

            // Right
            pushTri(v100, v101, v111, u11, u10, u01);
            pushTri(v100, v111, v110, u11, u01, u00);

            // Top
            pushTri(v110, v111, v011, u11, u10, u01);
            pushTri(v110, v011, v010, u11, u01, u00);

            // Bottom
            pushTri(v100, v000, v001, u11, u10, u01);
            pushTri(v100, v001, v101, u11, u01, u00);
        };

    // Define normalized UV helper for a 64x64 skin
    auto uvRect = [&](int x0, int y0, int w, int h) -> std::pair<glm::vec2, glm::vec2>
        {
            const float TW = 64.0f;
            const float TH = 64.0f;
            glm::vec2 a((float)x0 / TW, (float)y0 / TH);
            glm::vec2 b((float)(x0 + w) / TW, (float)(y0 + h) / TH);
            // note: skin images often have origin top-left; STB with flip_vertically_on_load(true) flips already
            return std::make_pair(a, b);
        };

    // Player proportions (meters/units)
    const float playerHeight = 1.8f;
    // parts heights
    const float headH = 0.5f;   // 8 px -> 0.5
    const float bodyH = 0.75f;  // 12 px -> 0.75
    const float legsH = playerHeight - headH - bodyH; // ~0.55

    // widths (slim)
    const float headW = 0.5f;
    const float bodyW = 0.5f;
    const float bodyD = 0.3f;
    const float armW = 0.2f; // slim arm
    const float armH = bodyH;
    const float legW = 0.25f;
    const float legD = 0.25f;

    // vertical offsets (origin = feet at y=0)
    float legMinY = 0.0f;
    float legMaxY = legsH;
    float bodyMinY = legMaxY;
    float bodyMaxY = bodyMinY + bodyH;
    float headMinY = bodyMaxY;
    float headMaxY = headMinY + headH;

    // approximate UV regions (these are coarse; tweak if you want exact mapping)
    // using standard 64x64 layout approximations:
    auto uvHead = uvRect(8, 8, 8, 8);        // head front
    auto uvBody = uvRect(20, 20, 8, 12);     // body front
    auto uvArm = uvRect(44, 20, 3, 12);     // slim arm front (3 px wide)
    auto uvLeg = uvRect(4, 20, 4, 12);      // leg front

    // push body parts (positions relative to origin at center X=0)
    // legs (left and right)
    float legXOffset = legW * 0.5f;
    // left leg
    pushCube(glm::vec3(-legW, legMinY, -legD * 0.5f),
        glm::vec3(0.0f, legMaxY, legD * 0.5f),
        uvLeg.first, uvLeg.second);
    // right leg
    pushCube(glm::vec3(0.0f, legMinY, -legD * 0.5f),
        glm::vec3(legW, legMaxY, legD * 0.5f),
        uvLeg.first, uvLeg.second);

    // body
    pushCube(glm::vec3(-bodyW * 0.5f, bodyMinY, -bodyD * 0.5f),
        glm::vec3(bodyW * 0.5f, bodyMaxY, bodyD * 0.5f),
        uvBody.first, uvBody.second);

    // head
    pushCube(glm::vec3(-headW * 0.5f, headMinY, -headW * 0.5f),
        glm::vec3(headW * 0.5f, headMaxY, headW * 0.5f),
        uvHead.first, uvHead.second);

    // arms (slim - left and right)
    float armY0 = bodyMinY + 0.05f;
    float armY1 = armY0 + armH;
    // left arm (positioned to left side)
    pushCube(glm::vec3(-bodyW * 0.5f - armW, armY0, -armW * 0.5f),
        glm::vec3(-bodyW * 0.5f, armY1, armW * 0.5f),
        uvArm.first, uvArm.second);
    // right arm
    pushCube(glm::vec3(bodyW * 0.5f, armY0, -armW * 0.5f),
        glm::vec3(bodyW * 0.5f + armW, armY1, armW * 0.5f),
        uvArm.first, uvArm.second);

    // upload skinVerts to GPU
    glGenVertexArrays(1, &skinVAO);
    glGenBuffers(1, &skinVBO);
    glBindVertexArray(skinVAO);
    glBindBuffer(GL_ARRAY_BUFFER, skinVBO);
    glBufferData(GL_ARRAY_BUFFER, skinVerts.size() * sizeof(float), skinVerts.data(), GL_STATIC_DRAW);
    // layout: vec3 pos, vec2 uv
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    GLsizei skinVertexCount = (GLsizei)(skinVerts.size() / 5);

    // After resources are ready, play background music (MP3 supported on Windows via MCI)
    Sound::PlayBackground("01. Roblox - Area 51 (Horror).mp3");

    // initial world blocks
    std::vector<glm::vec3> cubePositions;
    std::vector<int> cubeTypes;
    cubePositions.push_back(glm::vec3(0.0f, 0.0f, 0.0f)); cubeTypes.push_back(0);
    cubePositions.push_back(glm::vec3(2.0f, 0.0f, 0.0f)); cubeTypes.push_back(1);
    cubePositions.push_back(glm::vec3(-2.0f, 0.0f, 0.0f)); cubeTypes.push_back(2);

    const float rotSpeedStone = 1.0f, rotSpeedSand = 2.0f, rotSpeedBedrock = 0.5f;
    // const float groundLevel = -1.0f;

    // main loop
    while (!glfwWindowShouldClose(window))
    {
        float currentFrame = (float)glfwGetTime();
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window, deltaTime);

        // debounced toggles
        bool rPressed = glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS;
        if (rPressed && !prevRKey) rotateCubes = !rotateCubes;
        prevRKey = rPressed;
        bool ePressed = glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS;
        if (ePressed && !prevEKey) showGrid = !showGrid;
        prevEKey = ePressed;

        // hotbar slot keys
        bool k1 = glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS;
        if (k1 && !prevKey1) selectedSlot = 0;
        prevKey1 = k1;
        bool k2 = glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS;
        if (k2 && !prevKey2) selectedSlot = 1;
        prevKey2 = k2;
        bool k3 = glfwGetKey(window, GLFW_KEY_3) == GLFW_PRESS;
        if (k3 && !prevKey3) selectedSlot = 2;
        prevKey3 = k3;

        // physics
        verticalVel += gravity * deltaTime;
        cameraPos.y += verticalVel * deltaTime;
        if (cameraPos.y < groundLevel + eyeHeight) { cameraPos.y = groundLevel + eyeHeight; verticalVel = 0.0f; onGround = true; }

        // mouse clicks
        bool leftPressed = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        bool rightPressed = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;

        if (leftPressed && !prevLeftMouse) {
            int hit = RaycastHit(cameraPos, cameraFront, cubePositions, 6.0f);
            if (hit >= 0) { cubePositions.erase(cubePositions.begin() + hit); cubeTypes.erase(cubeTypes.begin() + hit); }
        }
        if (rightPressed && !prevRightMouse) {
            glm::vec3 placePos = cameraPos + cameraFront * 3.0f;
            placePos.x = std::round(placePos.x);
            placePos.y = std::round(placePos.y);
            placePos.z = std::round(placePos.z);
            if (glm::distance(placePos + glm::vec3(0.0f, eyeHeight, 0.0f), cameraPos) > 1.0f) {
                cubePositions.push_back(placePos);
                cubeTypes.push_back(glm::clamp(selectedSlot, 0, 2));
            }
        }
        prevLeftMouse = leftPressed; prevRightMouse = rightPressed;

        // clear & background (day-night)
        glDisable(GL_DEPTH_TEST);
        float dayPhase = (sin(currentFrame * 0.08f) + 1.0f) * 0.5f;
        glm::vec3 nightColor(0.02f, 0.03f, 0.06f), dayColor(0.55f, 0.75f, 0.95f);
        glm::vec3 clearC = nightColor + (dayColor - nightColor) * dayPhase;
        glClearColor(clearC.r, clearC.g, clearC.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // draw background quad (reuse bgProgram & bgVAO from original file)
        glUseProgram(bgProgram);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texBG);
        glBindVertexArray(bgVAO);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        // draw world cubes (reuse shaderProgram and VAO from original code)
        glEnable(GL_DEPTH_TEST);
        glUseProgram(shaderProgram);
        // set camera matrices for cube shader
        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);
        glm::mat4 projection = glm::perspective(glm::radians(fov), (float)SCR_WIDTH / SCR_HEIGHT, 0.1f, 100.0f);
        glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glBindVertexArray(VAO);
        // draw all cubes from cubePositions vector
        for (size_t i = 0; i < cubePositions.size(); ++i)
        {
            int type = cubeTypes[i];
            unsigned int tex = texStone;
            if (type == 1) { tex = texSand; }
            else if (type == 2) { tex = texBedrock; }

            // bind same texture to all samplers used by the cube shader
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, tex);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, tex);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, tex);

            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, cubePositions[i]);

            // rotate only if rotateCubes is true
            float speed = (type == 0 ? rotSpeedStone : (type == 1 ? rotSpeedSand : rotSpeedBedrock));
            float angle = rotateCubes ? (currentFrame * speed * (0.5f + (float)i * 0.08f)) : 0.0f;
            model = glm::rotate(model, angle, glm::vec3(0.4f, 1.0f, 0.2f));

            glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "model"), 1, GL_FALSE, glm::value_ptr(model));
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }

        // draw grid if enabled
        if (showGrid)
        {
            // bind a neutral texture (white) to avoid sampling invalid memory in fragment shader
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, whiteTex);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, whiteTex);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, whiteTex);

            glm::mat4 modelGrid = glm::mat4(1.0f);
            glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "model"), 1, GL_FALSE, glm::value_ptr(modelGrid));

            glBindVertexArray(gridVAO);
            // grid is built as pairs of line vertices -> draw with GL_LINES
            glDrawArrays(GL_LINES, 0, gridVertexCount);
        }

        // --- draw player model using skin shader ---
        glUseProgram(skinProgram);
        // bind skin texture
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texSkin);
        // model transform: place player in scene (standing on groundLevel), a bit in front of origin
        glm::mat4 playerModel = glm::mat4(1.0f);
        glm::vec3 playerPos = glm::vec3(0.0f, groundLevel, -3.0f);
        playerModel = glm::translate(playerModel, playerPos);
        // optional rotation to face camera (or static)
        // playerModel = glm::rotate(playerModel, glm::radians(180.0f), glm::vec3(0,1,0));
        glUniformMatrix4fv(glGetUniformLocation(skinProgram, "model"), 1, GL_FALSE, glm::value_ptr(playerModel));
        glUniformMatrix4fv(glGetUniformLocation(skinProgram, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(skinProgram, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glBindVertexArray(skinVAO);
        glDrawArrays(GL_TRIANGLES, 0, skinVertexCount);

        // --- draw crosshair on top ---
        glDisable(GL_DEPTH_TEST);
        glUseProgram(bgProgram);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, whiteTex);
        glBindVertexArray(crossVAO);
        glDrawArrays(GL_TRIANGLES, 0, 12);

        // restore GL state
        glEnable(GL_DEPTH_TEST);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // cleanup (VAO/VBO/Textures/Programs) - omitted here for brevity
    // In real file, delete created buffers, textures and programs as before.

    Sound::StopBackground();
    glfwTerminate();
    return 0;
}