// The Haunted Krusty Krab - DMET502 Project 2
// Room 1: dining room. Room 2: kitchen. Room 0: model-loading test scene (only with --room 0).
// Base: model-loading template main.cpp (window, callbacks, camera) + Lab 5 6_multiple_lights light uniforms.
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "camera.h"
#include "shader.h"
#include "model.h"

const int SCR_WIDTH = 1280, SCR_HEIGHT = 720;

Camera camera(glm::vec3(0.0f, 0.6f, 6.0f));
bool isMousePressed = false;

int currentRoom = 1; // 0 = test scene, 1 = dining room, 2 = kitchen
bool freeCamera = false; // true: template flying camera (room 0 or --cam); false: camera follows the player

// Player (temporary model: change the path and scale to replace it)
const char* PLAYER_MODEL = "models/player_placeholder/player.obj";
const float PLAYER_SCALE = 1.0f;
const float PLAYER_SPEED = 2.5f;       // metres per second
const float TURN_SPEED = 90.0f;        // degrees per second (Lab 4 ARROW_TURN_SPEED)
const float PLAYER_HALF_WIDTH = 0.3f;  // keeps the body out of the walls
const float CAMERA_DISTANCE = 2.0f;    // metres behind the player
const float PLAYER_HEIGHT = 1.6f;      // top of the head: what the third-person camera looks at
const float EYE_HEIGHT = 1.5f;         // first-person camera
glm::vec3 playerPosition(0.0f);        // where the feet are
float playerYaw = -90.0f;              // -90 = facing forward (-Z), same as camera.h
float viewPitch = -10.0f;              // looking up or down; never moves the player

// Camera views, in the same order as the on-screen buttons and the keys F1 to F4
enum View { TOP_VIEW, FRONT_VIEW, SIDE_VIEW, PERSPECTIVE_VIEW };
int currentView = PERSPECTIVE_VIEW;
bool firstPerson = false;              // PERSPECTIVE_VIEW: third person (false) or first person (true)
const float ROOM_HEIGHT = 3.2f;

// Interactions: press E near an object while facing it. The camera moves to the object,
// the object plays its animation once, and the camera goes back.
enum InteractiveObject { NOT_INTERACTIVE = -1, DOOR, CLOCK, FRIDGE, POT, INTERACTIVE_COUNT };
enum Stage { NO_INTERACTION, CAMERA_IN, ANIMATING, CAMERA_OUT };

struct Interaction {
    int room;
    glm::vec3 position;       // the point the player must be near, face and see
    float maxDistance;        // metres, measured on the floor
    float maxAngle;           // degrees to each side of where the player faces
    glm::vec3 cameraPosition; // close-up view
    glm::vec3 cameraTarget;
    float duration;           // seconds of animation
};

const Interaction interactions[INTERACTIVE_COUNT] = { // same order as enum InteractiveObject
    { 1, glm::vec3( 0.0f, 1.5f,  -3.9f),  2.5f, 35.0f, glm::vec3(-1.4f,  1.5f,  -2.2f),   glm::vec3(-0.2f, 1.5f,  -3.5f),   2.5f }, // door (from the left: open leaves show their faces)
    { 1, glm::vec3(-2.0f, 2.2f,  -3.95f), 2.0f, 25.0f, glm::vec3(-2.0f,  2.2f,  -3.15f),  glm::vec3(-2.0f, 2.2f,  -3.9f),   3.0f }, // clock
    { 2, glm::vec3( 2.5f, 1.3f,  -1.43f), 1.8f, 30.0f, glm::vec3( 1.5f,  1.35f, -1.45f),  glm::vec3( 3.0f, 1.3f,  -1.45f),  2.5f }, // fridge
    { 2, glm::vec3(-3.0f, 0.95f, -1.08f), 1.2f, 20.0f, glm::vec3(-2.66f, 1.0f,  -1.075f), glm::vec3(-3.0f, 0.97f, -1.075f), 2.5f }  // pot (leaves room for the lifted lid)
};
const float CAMERA_TRAVEL_TIME = 1.0f; // seconds, each way

// Light intensity, changed with Z, X and C. Kept when switching rooms.
float directionalLevel = 1.0f;
float pointLevel = 1.0f;
float spotLevel = 1.0f;

// Horror mode (H): the camera shakes, the lights flicker and objects move on their own.
// Everything is calculated from horrorTime and nothing is overwritten, so switching it off restores the room.
bool horrorMode = false;
float horrorTime = 0.0f;               // seconds since H was pressed

int activeObject = NOT_INTERACTIVE;
int stage = NO_INTERACTION;
float stageTime = 0.0f;                // seconds since the current stage started

// Entrance door: it opens a little when the player is near. E shows it opening fully (interaction),
// ENTER does the same but then takes the player to the kitchen.
const float DOOR_AJAR_ANGLE = 30.0f;   // degrees
const float DOOR_OPEN_ANGLE = 80.0f;
const float DOOR_HOLD_TIME = 0.3f;     // seconds the door stays fully open before the kitchen appears
float doorAjar = 0.0f;                 // 0 = closed, 1 = DOOR_AJAR_ANGLE
bool enteringRoom = false;             // true after ENTER, false after E

// Furniture that can block the view of an interactive object (measured sizes, in metres).
// The interactive objects are not in this list, so an object never blocks itself.
struct Obstacle { int room; float minX, maxX, minZ, maxZ, height; };
const Obstacle obstacles[] = {
    { 1,  1.45f,  2.57f, -3.41f, -2.38f, 1.51f }, // menu board
    { 1,  2.63f,  3.64f, -1.86f, -0.14f, 1.09f }, // cashier counter
    { 1, -4.90f, -4.30f, -2.30f, -0.70f, 1.70f }, // aquarium
    { 2, -3.48f, -2.87f, -0.80f,  0.40f, 1.18f }, // cabinet
    { 2,  2.85f,  3.45f, -0.66f,  0.26f, 1.90f }, // shelf
    { 2,  2.35f,  3.45f,  0.60f,  2.20f, 1.38f }  // cart
};

//time calculation
float deltaTime = 0.0f, lastFrame = 0.0f;
float lastX = SCR_WIDTH / 2.0f, lastY = SCR_HEIGHT / 2.0f;

// Distance from the middle of the current room to its walls (x = side walls, y = back and front walls)
glm::vec2 roomHalfSize()
{
    if (currentRoom == 2) return glm::vec2(3.5f, 2.5f); // kitchen
    return glm::vec2(5.0f, 4.0f);                       // dining room
}

// Direction the player faces, flat on the floor (Lab 4 yaw formula without the pitch)
glm::vec3 playerForward()
{
    float yaw = glm::radians(playerYaw);
    return glm::vec3(cos(yaw), 0.0f, sin(yaw));
}

// First or third person, calculated from the player.
void usePerspectiveCamera()
{
    glm::vec3 up(0.0f, 1.0f, 0.0f);
    if (firstPerson) {
        camera = Camera(playerPosition + glm::vec3(0.0f, EYE_HEIGHT, 0.0f), up, playerYaw, viewPitch);
        return;
    }
    // third person: start at the top of the head and step back along the view direction
    glm::vec3 head = playerPosition + glm::vec3(0.0f, PLAYER_HEIGHT, 0.0f);
    float pitch = glm::clamp(viewPitch, -50.0f, 30.0f); // keeps the camera between floor and ceiling
    camera = Camera(head, up, playerYaw, pitch);
    camera.Position = head - camera.Front * CAMERA_DISTANCE;
}

// Sets the camera for the current view. Runs every frame, so it always follows the player.
void updateCamera()
{
    glm::vec3 up(0.0f, 1.0f, 0.0f);
    glm::vec3 middle(0.0f, ROOM_HEIGHT / 2.0f, 0.0f);

    if (currentView == TOP_VIEW) // looking straight down, so "up" on the screen is the back wall (-Z)
        camera = Camera(glm::vec3(0.0f, 12.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f), -90.0f, -90.0f);
    else if (currentView == FRONT_VIEW)
        camera = Camera(middle + glm::vec3(0.0f, 0.0f, 12.0f), up, -90.0f, 0.0f);
    else if (currentView == SIDE_VIEW) // from the left: the kitchen's tall furniture is on the right
        camera = Camera(middle + glm::vec3(-12.0f, 0.0f, 0.0f), up, 0.0f, 0.0f);
    else
        usePerspectiveCamera();
}

// Top, front and side use an orthographic projection (Lab 4) that fits the whole room plus a 25% margin.
glm::mat4 getProjection(float aspect)
{
    if (freeCamera || currentView == PERSPECTIVE_VIEW || stage != NO_INTERACTION)
        return glm::perspective(glm::radians(camera.Zoom), aspect, 0.1f, 100.0f);

    glm::vec2 room = roomHalfSize();
    float halfWidth = (currentView == SIDE_VIEW) ? room.y : room.x;
    float halfHeight = (currentView == TOP_VIEW) ? room.y : ROOM_HEIGHT / 2.0f;
    halfHeight = glm::max(halfHeight, halfWidth / aspect) * 1.25f;
    return glm::ortho(-halfHeight * aspect, halfHeight * aspect, -halfHeight, halfHeight, 0.1f, 100.0f);
}

// What a button or its key does. Pressing PERSPECTIVE again switches third person <-> first person.
void pressButton(int button)
{
    if (stage != NO_INTERACTION) return; // not during an interaction
    if (button == PERSPECTIVE_VIEW && currentView == PERSPECTIVE_VIEW) firstPerson = !firstPerson;
    currentView = button;
}

// Buttons in screen coordinates (-1 to 1, as in Lab 3): the four camera buttons are a column
// in the top-left corner, and ENTER is at the bottom centre.
const int ENTER_BUTTON = 4; // after the four camera buttons of enum View
const int BUTTON_COUNT = 5;
const glm::vec2 BUTTON_SIZE(0.22f, 0.095f);

int findInteraction(); // written below, with the interactions

// ENTER is only there when the player is near the entrance door and facing it.
bool isButtonVisible(int button)
{
    return button != ENTER_BUTTON || findInteraction() == DOOR;
}

glm::vec2 buttonTopLeft(int button)
{
    if (button == ENTER_BUTTON) return glm::vec2(-BUTTON_SIZE.x / 2.0f, -0.82f);
    return glm::vec2(-0.98f, 0.97f - button * (BUTTON_SIZE.y + 0.018f));
}

// Returns the button under the mouse, or -1 if there is none.
int buttonUnderMouse(GLFWwindow* window)
{
    double mouseX, mouseY;
    int width, height;
    glfwGetCursorPos(window, &mouseX, &mouseY);
    glfwGetWindowSize(window, &width, &height);
    if (width == 0 || height == 0) return -1; // minimized window
    float x = 2.0f * (float)mouseX / width - 1.0f; // window pixels -> screen coordinates (Lab 3)
    float y = 1.0f - 2.0f * (float)mouseY / height;

    for (int i = 0; i < BUTTON_COUNT; i++) {
        if (!isButtonVisible(i)) continue;
        glm::vec2 corner = buttonTopLeft(i);
        if (x >= corner.x && x <= corner.x + BUTTON_SIZE.x && y <= corner.y && y >= corner.y - BUTTON_SIZE.y)
            return i;
    }
    return -1;
}

// WASD walks, the arrow keys turn the view.
void movePlayer(GLFWwindow* window)
{
    float time = glm::min(deltaTime, 0.1f); // a very long frame (loading, lag) must not cause a jump

    if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS) playerYaw -= TURN_SPEED * time;
    if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS) playerYaw += TURN_SPEED * time;
    if (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS) viewPitch += TURN_SPEED * time;
    if (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS) viewPitch -= TURN_SPEED * time;
    viewPitch = glm::clamp(viewPitch, -60.0f, 60.0f);

    glm::vec3 forward = playerForward();
    glm::vec3 right = glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 direction(0.0f);
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) direction += forward;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) direction -= forward;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) direction += right;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) direction -= right;
    if (glm::length(direction) > 0.01f) // normalize: walking diagonally is not faster
        playerPosition += glm::normalize(direction) * PLAYER_SPEED * time;

    // Room boundaries: x and z are limited separately, so the player slides along the walls.
    glm::vec2 limit = roomHalfSize() - PLAYER_HALF_WIDTH;
    playerPosition.x = glm::clamp(playerPosition.x, -limit.x, limit.x);
    playerPosition.z = glm::clamp(playerPosition.z, -limit.y, limit.y);
}

// Walks along the line from the player's eyes to a point and checks whether it goes through furniture.
bool canSee(glm::vec3 point)
{
    glm::vec3 eyes = playerPosition + glm::vec3(0.0f, EYE_HEIGHT, 0.0f);
    for (int i = 1; i < 50; i++) {
        glm::vec3 p = glm::mix(eyes, point, i / 50.0f);
        for (const Obstacle& o : obstacles)
            if (o.room == currentRoom && p.x > o.minX && p.x < o.maxX && p.z > o.minZ && p.z < o.maxZ && p.y < o.height)
                return false;
    }
    return true;
}

// Finds the nearest interactive object that is close enough, in front of the player and visible.
int findInteraction()
{
    int nearest = NOT_INTERACTIVE;
    float nearestDistance = 0.0f;
    for (int i = 0; i < INTERACTIVE_COUNT; i++) {
        if (interactions[i].room != currentRoom) continue;

        glm::vec3 toObject = interactions[i].position - playerPosition;
        toObject.y = 0.0f; // distance and angle are measured on the floor
        float distance = glm::length(toObject);
        if (distance > interactions[i].maxDistance || distance < 0.01f) continue;

        // The dot product of two unit vectors is the cosine of the angle between them (Lab 5 spotlight)
        float cosAngle = glm::dot(playerForward(), toObject / distance);
        if (cosAngle < glm::cos(glm::radians(interactions[i].maxAngle))) continue;

        if (!canSee(interactions[i].position)) continue;
        if (nearest == NOT_INTERACTIVE || distance < nearestDistance) {
            nearest = i;
            nearestDistance = distance;
        }
    }
    return nearest;
}

// E key
void startInteraction()
{
    if (stage != NO_INTERACTION) return;

    int nearest = findInteraction();
    if (nearest == NOT_INTERACTIVE) return;

    activeObject = nearest;
    stage = CAMERA_IN;
    stageTime = 0.0f;
}

// Enter key or ENTER button: the door interaction, but processInput() changes the room once the door is open.
void enterThroughDoor()
{
    if (stage != NO_INTERACTION || findInteraction() != DOOR) return;
    startInteraction();
    enteringRoom = true;
}

// Also used to cancel. Parts only move while ANIMATING, so the object is back to its original state.
void endInteraction()
{
    enteringRoom = false;
    activeObject = NOT_INTERACTIVE;
    stage = NO_INTERACTION;
    stageTime = 0.0f;
}

// Runs every frame of an interaction instead of movePlayer() and updateCamera().
// It never changes the player or the current view, so normal navigation continues exactly where it stopped.
void updateInteraction()
{
    const Interaction& object = interactions[activeObject];
    stageTime += glm::min(deltaTime, 0.1f);
    float stageLength = (stage == ANIMATING) ? object.duration : CAMERA_TRAVEL_TIME;
    if (stageTime >= stageLength) {
        if (stage == CAMERA_OUT) {
            endInteraction();
            updateCamera();
            return;
        }
        stage++; // CAMERA_IN -> ANIMATING -> CAMERA_OUT
        stageTime = 0.0f;
    }

    // 0 = navigation camera, 1 = close-up
    float closeUp = 1.0f;
    if (stage == CAMERA_IN) closeUp = stageTime / CAMERA_TRAVEL_TIME;
    if (stage == CAMERA_OUT) closeUp = 1.0f - stageTime / CAMERA_TRAVEL_TIME;
    closeUp = glm::smoothstep(0.0f, 1.0f, closeUp); // gentle start and stop

    usePerspectiveCamera();
    glm::vec3 position = glm::mix(camera.Position, object.cameraPosition, closeUp);
    glm::vec3 target = glm::mix(camera.Position + camera.Front * CAMERA_DISTANCE, object.cameraTarget, closeUp);

    // camera.h needs angles: the reverse of its yaw and pitch formula
    glm::vec3 front = glm::normalize(target - position);
    float yaw = glm::degrees(atan2(front.z, front.x));
    float pitch = glm::degrees(asin(front.y));
    camera = Camera(position, glm::vec3(0.0f, 1.0f, 0.0f), yaw, pitch);
}

// Opens the door a little while the player is near it and closes it again (Lab 4: deltaTime).
void updateDoor()
{
    glm::vec3 toDoor = interactions[DOOR].position - playerPosition;
    toDoor.y = 0.0f;
    bool isNear = !freeCamera && currentRoom == 1 && glm::length(toDoor) <= interactions[DOOR].maxDistance;
    float change = glm::min(deltaTime, 0.1f) / 0.8f; // 0.8 seconds to open or close
    doorAjar = glm::clamp(isNear ? doorAjar + change : doorAjar - change, 0.0f, 1.0f);
}

// How far the door leaves are open, in degrees: the larger of "ajar" and the interaction's animation.
float doorAngle()
{
    float ajar = DOOR_AJAR_ANGLE * doorAjar;
    if (stage != ANIMATING || activeObject != DOOR) return ajar;

    float progress = stageTime / interactions[DOOR].duration;
    if (enteringRoom) progress = glm::min(progress, 0.5f); // stays fully open instead of closing
    return glm::max(ajar, DOOR_OPEN_ANGLE * glm::sin(glm::radians(180.0f * progress)));
}

// Puts the player at the room's starting point, with space behind for the camera.
void resetPlayer()
{
    if (currentRoom == 2) playerPosition = glm::vec3(0.0f, 0.0f, -0.2f);
    else playerPosition = glm::vec3(0.0f, 0.0f, 0.8f);
    playerYaw = -90.0f;
    viewPitch = -10.0f;
}

// Shows a room with the player at its starting point. The current view is kept.
void enterRoom(int room)
{
    endInteraction(); // switching rooms cancels it
    doorAjar = 0.0f;
    currentRoom = room;
    freeCamera = (room == 0);
    resetPlayer();
    if (room == 0) camera = Camera(glm::vec3(0.0f, 0.6f, 6.0f));
    else updateCamera();
    std::cout << "Room " << room << std::endl;
}

// 100% -> 50% -> off -> 100%
float nextLevel(float level)
{
    if (level == 1.0f) return 0.5f;
    if (level == 0.5f) return 0.0f;
    return 1.0f;
}

// Small camera shake in degrees, weaker during an interaction so the object stays in the picture.
// It turns the finished view matrix: the camera and the player are not changed.
glm::mat4 shakeMatrix()
{
    float strength = (stage == NO_INTERACTION) ? 1.0f : 0.5f;
    glm::mat4 shake(1.0f);
    shake = glm::rotate(shake, glm::radians(0.8f * strength * glm::sin(7.0f * horrorTime)), glm::vec3(0.0f, 0.0f, 1.0f));  // tilt
    shake = glm::rotate(shake, glm::radians(0.5f * strength * glm::sin(13.0f * horrorTime)), glm::vec3(1.0f, 0.0f, 0.0f)); // up and down
    shake = glm::rotate(shake, glm::radians(0.5f * strength * glm::sin(17.0f * horrorTime)), glm::vec3(0.0f, 1.0f, 0.0f)); // left and right
    return shake;
}

// Keys 1 and 2 choose the room (GLFW_PRESS: once per key press, as in Lab 3)
void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_1) enterRoom(1);
    if (key == GLFW_KEY_2) enterRoom(2);
    if (!freeCamera && key == GLFW_KEY_E) startInteraction();
    if (!freeCamera && key == GLFW_KEY_ENTER) enterThroughDoor();
    if (!freeCamera && key == GLFW_KEY_Z) directionalLevel = nextLevel(directionalLevel);
    if (!freeCamera && key == GLFW_KEY_X) pointLevel = nextLevel(pointLevel);
    if (!freeCamera && key == GLFW_KEY_C) spotLevel = nextLevel(spotLevel);
    if (!freeCamera && key == GLFW_KEY_H) {
        horrorMode = !horrorMode;
        horrorTime = 0.0f;
    }
    if (!freeCamera && key >= GLFW_KEY_F1 && key <= GLFW_KEY_F4) pressButton(key - GLFW_KEY_F1);
}

//Input: the player walks in rooms 1 and 2; room 0 and --cam keep the template's flying camera
void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    updateDoor();
    if (stage != NO_INTERACTION) {
        updateInteraction();
        bool doorFullyOpen = stage == ANIMATING && stageTime >= interactions[DOOR].duration / 2.0f + DOOR_HOLD_TIME;
        if (enteringRoom && doorFullyOpen) enterRoom(2);
        return;
    }
    if (!freeCamera) {
        movePlayer(window);
        updateCamera();
        return;
    }

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) camera.ProcessKeyboard(FORWARD, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) camera.ProcessKeyboard(BACKWARD, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) camera.ProcessKeyboard(LEFT, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) camera.ProcessKeyboard(RIGHT, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) camera.ProcessKeyboard(UP, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS) camera.ProcessKeyboard(DOWN, deltaTime);
}

void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods)
{
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;
    if (action == GLFW_PRESS) isMousePressed = true;
    else if (action == GLFW_RELEASE) isMousePressed = false;

    if (action == GLFW_PRESS && !freeCamera) {
        int clickedButton = buttonUnderMouse(window);
        if (clickedButton == ENTER_BUTTON) enterThroughDoor();
        else if (clickedButton != -1) pressButton(clickedButton);
    }
}

void cursorPosCallback(GLFWwindow* window, double xpos, double ypos)
{
    float x = (float)xpos, y = (float)ypos;
    if (isMousePressed && freeCamera)
        camera.ProcessMouseMovement(x - lastX, lastY - y);
    lastX = x;
    lastY = y;
}

void scrollCallback(GLFWwindow* window, double xoffset, double yoffset)
{
    camera.ProcessMouseScroll((float)yoffset);
}

void framebufferSizeCallback(GLFWwindow* window, int width, int height)
{
    glViewport(0, 0, width, height);
}

// Test hook: saves the current framebuffer as a 24-bit BMP (used by `--shot <file>` to verify rendering).
bool saveScreenshotBMP(const std::string& path, int w, int h)
{
    int rowSize = (w * 3 + 3) & ~3; // BMP rows are padded to 4 bytes
    std::vector<unsigned char> pixels(rowSize * h);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, w, h, GL_BGR, GL_UNSIGNED_BYTE, pixels.data()); // bottom-up, like BMP
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    unsigned int fileSize = 54 + (unsigned int)pixels.size();
    unsigned char header[54] = { 'B','M' };
    auto put32 = [&](int off, unsigned int v) { for (int i = 0; i < 4; i++) header[off + i] = (v >> (8 * i)) & 0xFF; };
    put32(2, fileSize); put32(10, 54); put32(14, 40); put32(18, w); put32(22, h);
    header[26] = 1; header[28] = 24;
    put32(34, (unsigned int)pixels.size());
    f.write((char*)header, 54);
    f.write((char*)pixels.data(), pixels.size());
    return true;
}

// Lights of the test scene (Lab 5 light setup): every field of every light must be set (an unset point light has
// constant = 0, which divides by zero in the attenuation).
void setLights(Shader& shader)
{
    shader.setVec3("viewPos", camera.Position);
    shader.setFloat("material.shininess", 32.0f);

    // directional: dim blue-green "underwater daylight" from above
    shader.setVec3("dirLight.direction", -0.3f, -1.0f, -0.4f);
    shader.setVec3("dirLight.ambient", 0.08f, 0.10f, 0.12f);
    shader.setVec3("dirLight.diffuse", 0.35f, 0.40f, 0.45f);
    shader.setVec3("dirLight.specular", 0.4f, 0.4f, 0.4f);

    // point lights: warm lamp left, cool lamp right, two switched off (Lab 5 range-50 attenuation)
    glm::vec3 pos[4] = { {-2.5f, 1.5f, 1.5f}, {2.5f, 1.5f, 1.5f}, {0, 0, 0}, {0, 0, 0} };
    glm::vec3 col[4] = { {1.0f, 0.75f, 0.45f}, {0.45f, 0.65f, 1.0f}, {0, 0, 0}, {0, 0, 0} };
    for (int i = 0; i < 4; i++) {
        std::string p = "pointLights[" + std::to_string(i) + "].";
        shader.setVec3(p + "position", pos[i]);
        shader.setFloat(p + "constant", 1.0f);
        shader.setFloat(p + "linear", 0.09f);
        shader.setFloat(p + "quadratic", 0.032f);
        shader.setVec3(p + "ambient", col[i] * 0.05f);
        shader.setVec3(p + "diffuse", col[i]);
        shader.setVec3(p + "specular", col[i]);
    }

    // spotlight: shines straight down on the centre model, soft edge 12.5 -> 17.5 degrees
    shader.setVec3("spotLight.position", 0.0f, 4.0f, 0.0f);
    shader.setVec3("spotLight.direction", 0.0f, -1.0f, 0.0f);
    shader.setFloat("spotLight.cutOff", glm::cos(glm::radians(12.5f)));
    shader.setFloat("spotLight.outerCutOff", glm::cos(glm::radians(17.5f)));
    shader.setFloat("spotLight.constant", 1.0f);
    shader.setFloat("spotLight.linear", 0.09f);
    shader.setFloat("spotLight.quadratic", 0.032f);
    shader.setVec3("spotLight.ambient", 0.0f, 0.0f, 0.0f);
    shader.setVec3("spotLight.diffuse", 1.0f, 1.0f, 1.0f);
    shader.setVec3("spotLight.specular", 1.0f, 1.0f, 1.0f);
}

// Lights of the dining room and kitchen (Lab 5 6_multiple_lights uniforms).
// Every colour is multiplied by its light's level, so level 0 switches that light off completely.
void setRoomLights(Shader& shader)
{
    shader.setVec3("viewPos", camera.Position);
    shader.setFloat("material.shininess", 32.0f);

    // Horror mode changes these copies, never the Z, X and C levels (Lab 5 3_materials: light changing with sin(time))
    float directional = directionalLevel, point = pointLevel, spot = spotLevel;
    if (horrorMode) {
        directional *= 0.35f;
        point *= 0.55f + 0.2f * glm::sin(6.0f * horrorTime) * glm::sin(2.0f * horrorTime); // soft flicker
        spot *= 0.7f;
    }

    // directional: dim blue-green "underwater daylight", the same in both rooms
    glm::vec3 daylight = glm::vec3(0.70f, 0.88f, 1.0f) * directional;
    shader.setVec3("dirLight.direction", -0.4f, -1.0f, -0.6f); // the way the light travels
    shader.setVec3("dirLight.ambient", daylight * 0.3f);
    shader.setVec3("dirLight.diffuse", daylight * 0.4f);
    shader.setVec3("dirLight.specular", daylight * 0.15f);

    // point lights: two per room, the other two stay off (black)
    glm::vec3 position[4] = { glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) };
    glm::vec3 color[4] = { glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) };
    if (currentRoom == 1) { // the two hanging lamps
        position[0] = glm::vec3(-2.2f, 2.3f, 0.3f);
        position[1] = glm::vec3( 2.4f, 2.3f, 0.3f);
        color[0] = color[1] = glm::vec3(1.0f, 0.78f, 0.5f);
    }
    else { // ceiling light and the stove's orange glow
        position[0] = glm::vec3(0.0f, 2.8f, 0.4f);
        color[0] = glm::vec3(0.85f, 0.85f, 0.78f);
        position[1] = glm::vec3(-2.5f, 1.6f, -1.1f);
        color[1] = glm::vec3(0.75f, 0.36f, 0.14f);
    }
    for (int i = 0; i < 4; i++) {
        std::string p = "pointLights[" + std::to_string(i) + "].";
        glm::vec3 light = color[i] * point;
        shader.setVec3(p + "position", position[i]);
        shader.setFloat(p + "constant", 1.0f);
        shader.setFloat(p + "linear", 0.09f);
        shader.setFloat(p + "quadratic", 0.032f);
        shader.setVec3(p + "ambient", light * 0.12f);
        shader.setVec3(p + "diffuse", light * 0.9f);
        shader.setVec3(p + "specular", light * 0.3f);
    }

    // spotlight with a soft edge: cashier counter or kitchen counter
    glm::vec3 spotColor, spotDirection, sweep; // sweep: the way it moves in horror mode
    if (currentRoom == 1) {
        spotColor = glm::vec3(1.0f, 0.95f, 0.8f) * spot;
        shader.setVec3("spotLight.position", 1.6f, 3.1f, -0.9f);
        spotDirection = glm::vec3(1.5f, -1.9f, 0.0f);
        sweep = glm::vec3(0.0f, 0.0f, 0.8f);
        shader.setFloat("spotLight.cutOff", glm::cos(glm::radians(18.0f)));
        shader.setFloat("spotLight.outerCutOff", glm::cos(glm::radians(25.0f)));
    }
    else {
        spotColor = glm::vec3(0.8f, 1.0f, 0.95f) * spot;
        shader.setVec3("spotLight.position", 0.0f, 3.1f, -0.9f);
        spotDirection = glm::vec3(0.0f, -2.2f, -1.1f);
        sweep = glm::vec3(0.8f, 0.0f, 0.0f);
        shader.setFloat("spotLight.cutOff", glm::cos(glm::radians(22.0f)));
        shader.setFloat("spotLight.outerCutOff", glm::cos(glm::radians(30.0f)));
    }
    if (horrorMode) spotDirection = glm::normalize(spotDirection + sweep * glm::sin(horrorTime));
    shader.setVec3("spotLight.direction", spotDirection);
    shader.setFloat("spotLight.constant", 1.0f);
    shader.setFloat("spotLight.linear", 0.09f);
    shader.setFloat("spotLight.quadratic", 0.032f);
    shader.setVec3("spotLight.ambient", 0.0f, 0.0f, 0.0f);
    shader.setVec3("spotLight.diffuse", spotColor);
    shader.setVec3("spotLight.specular", spotColor * 0.4f);
}

// Gives an image texture to the parts called `partName` that have none (glass, bottles, foil).
// Parts that already have a colour image, such as the bottle labels, are left alone.
void addMissingTexture(Model& model, const std::string& partName,
                       const std::string& folder, const std::string& imageFile, float opacity)
{
    Texture texture;
    texture.id = TextureFromFile(imageFile.c_str(), folder); // 0 if the image can't be read
    texture.type = "texture_diffuse";
    texture.path = imageFile;
    if (texture.id == 0) {
        std::cerr << "ERROR: could not load " << folder << "/" << imageFile << " for part '" << partName << "'\n";
        return;
    }

    int partsChanged = 0;
    for (Mesh& mesh : model.meshes) {
        bool hasImage = false;
        for (Texture& t : mesh.textures)
            if (t.type == "texture_diffuse") hasImage = true;

        if (mesh.name == partName && !hasImage) {
            mesh.textures.push_back(texture);
            mesh.color.a = opacity; // 1 = solid, 0 = invisible
            partsChanged++;
        }
    }

    if (partsChanged == 0)
        std::cerr << "ERROR: no untextured part named '" << partName << "' was found\n";
    else
        std::cout << imageFile << " added to " << partsChanged << " part(s) named '" << partName << "'\n";
}

// Which part of the room an object belongs to (see isHidden)
enum RoomSide { FURNITURE, CEILING, BACK_WALL, FRONT_WALL, LEFT_WALL, RIGHT_WALL, ON_BACK_WALL };

// How an object moves on its own in horror mode (see horrorMovement)
enum HorrorMove { NO_MOVE, FLOATING, SWINGING_LAMP, SWINGING_PAN, SWINGING_SPOON };

// One model placed in a room. The same model can be placed several times.
struct SceneObject {
    Model* model;
    glm::mat4 transform;
    int side = FURNITURE;
    int interactive = NOT_INTERACTIVE;
    int horrorMove = NO_MOVE;
    float halfWidth = 0.0f; // only for ON_BACK_WALL: how far it reaches left and right,
    float bottom = 0.0f;    // and the height of its lowest point
};

// Builds a model matrix: scale first, then rotate (degrees around X and Y), then move.
glm::mat4 place(glm::vec3 position, float rotateY = 0.0f, float scale = 1.0f, float rotateX = 0.0f)
{
    glm::mat4 model(1.0f);
    model = glm::translate(model, position);
    model = glm::rotate(model, glm::radians(rotateY), glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::rotate(model, glm::radians(rotateX), glm::vec3(1.0f, 0.0f, 0.0f));
    model = glm::scale(model, glm::vec3(scale));
    return model;
}

// Walls and the ceiling are skipped when the camera is on their outer side, so we can see into the room.
// Each one is checked on its own: near a corner the camera can be outside two walls, and both are skipped.
bool isHidden(const SceneObject& object)
{
    if (freeCamera) return false; // --cam draws everything
    glm::vec2 room = roomHalfSize();
    if (object.side == CEILING) return camera.Position.y > ROOM_HEIGHT;
    if (object.side == BACK_WALL) return camera.Position.z < -room.y;
    if (object.side == FRONT_WALL) return camera.Position.z > room.y;
    if (object.side == LEFT_WALL) return camera.Position.x < -room.x;
    if (object.side == RIGHT_WALL) return camera.Position.x > room.x;

    // Door, clock, pans and spoons: skipped only if the camera is behind their wall
    // and they are between the camera and the player.
    if (object.side == ON_BACK_WALL && camera.Position.z < -room.y) {
        // the point where the line from the player's head to the camera goes through the wall
        glm::vec3 head = playerPosition + glm::vec3(0.0f, PLAYER_HEIGHT, 0.0f);
        float t = (-room.y - head.z) / (camera.Position.z - head.z);
        glm::vec3 crossing = head + t * (camera.Position - head);
        float gap = glm::abs(object.transform[3].x - crossing.x); // column 3 = position
        return gap < object.halfWidth + PLAYER_HALF_WIDTH && object.bottom < crossing.y;
    }
    return false;
}

// Rotates around a pivot: move the pivot to the origin, rotate, move it back.
glm::mat4 rotateAround(glm::vec3 pivot, float degrees, glm::vec3 axis)
{
    glm::mat4 matrix = glm::translate(glm::mat4(1.0f), pivot);
    matrix = glm::rotate(matrix, glm::radians(degrees), axis);
    return glm::translate(matrix, -pivot);
}

// Extra movement of one part of the active object or the entrance door. The pivots are the hinges stored in the model files.
glm::mat4 partMovement(const std::string& part)
{
    glm::vec3 yAxis(0.0f, 1.0f, 0.0f), zAxis(0.0f, 0.0f, 1.0f);
    if (part == "large_castle_door_left") return rotateAround(glm::vec3(-0.987f, 0.0f, 0.022f), -doorAngle(), yAxis);
    if (part == "large_castle_door_right") return rotateAround(glm::vec3(0.896f, 0.0f, 0.021f), doorAngle(), yAxis);
    if (stage != ANIMATING) return glm::mat4(1.0f); // only the door moves outside an interaction

    float progress = stageTime / interactions[activeObject].duration; // 0 to 1
    float open = glm::sin(glm::radians(180.0f * progress));           // 0 -> 1 -> 0: opens and closes

    // clockwise, whole turns; the clock's centre is its origin
    if (part == "wall_clock_second_hand") return rotateAround(glm::vec3(0.0f), -360.0f * 12.0f * progress, zAxis);
    if (part == "wall_clock_minute_hand") return rotateAround(glm::vec3(0.0f), -360.0f * 6.0f * progress, zAxis);
    if (part == "wall_clock_hours_hand") return rotateAround(glm::vec3(0.0f), -360.0f * progress, zAxis);

    if (part == "FridgeDoor" || part == "FridgeDoorInner" || part == "FridgeGlass")
        return rotateAround(glm::vec3(0.376f, 0.0f, 0.429f), 100.0f * open, yAxis);

    if (part == "pot_enamel_01_lid") { // lifts 6 cm and shakes from side to side
        float rattle = 0.006f * open * glm::sin(glm::radians(360.0f * 10.0f * progress));
        return glm::translate(glm::mat4(1.0f), glm::vec3(rattle, 0.06f * open, 0.0f));
    }
    return glm::mat4(1.0f); // every other part stays still
}

// Same as Model::Draw (solid parts first, then glass), but each part gets its own movement.
void drawMovingObject(SceneObject& object, Shader& shader)
{
    for (Mesh& mesh : object.model->meshes) {
        if (mesh.IsTransparent()) continue;
        shader.setMat4("model", object.transform * partMovement(mesh.name));
        mesh.Draw(shader);
    }
    for (Mesh& mesh : object.model->meshes) {
        if (!mesh.IsTransparent()) continue;
        shader.setMat4("model", object.transform * partMovement(mesh.name));
        mesh.Draw(shader);
    }
}

// Extra movement of a whole object in horror mode, in the model's own coordinates.
glm::mat4 horrorMovement(int move)
{
    float swing = glm::sin(2.0f * horrorTime); // -1 to 1
    if (move == FLOATING) { // rises up to 20 cm and turns around its own centre
        float height = 0.1f - 0.1f * glm::cos(horrorTime);
        glm::mat4 matrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, height, 0.0f));
        return glm::rotate(matrix, glm::radians(30.0f * horrorTime), glm::vec3(0.0f, 1.0f, 0.0f));
    }
    // the lamp's origin is at its ceiling plates; pans and spoons swing from the top of the handle
    if (move == SWINGING_LAMP) return rotateAround(glm::vec3(0.0f), 6.0f * swing, glm::vec3(1.0f, 0.0f, 0.0f));
    if (move == SWINGING_PAN) return rotateAround(glm::vec3(0.0f, 0.0f, -0.345f), 12.0f * swing, glm::vec3(0.0f, 1.0f, 0.0f));
    if (move == SWINGING_SPOON) return rotateAround(glm::vec3(0.010f, 0.0f, -0.185f), 12.0f * swing, glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::mat4(1.0f);
}

void drawRoom(std::vector<SceneObject>& room, Shader& shader)
{
    for (SceneObject& object : room) {
        if (isHidden(object)) continue;
        bool isActive = stage == ANIMATING && object.interactive == activeObject;
        bool isAjarDoor = object.interactive == DOOR && doorAjar > 0.0f;
        if (isActive || isAjarDoor) {
            drawMovingObject(object, shader);
            continue;
        }
        glm::mat4 transform = object.transform; // a copy: the original is never changed
        if (horrorMode && !freeCamera) transform = transform * horrorMovement(object.horrorMove);
        shader.setMat4("model", transform);
        object.model->Draw(shader);
    }
}

// Opens the window and prepares OpenGL. Returns nullptr if something fails.
GLFWwindow* createWindow()
{
    if (!glfwInit()) return nullptr;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "The Haunted Krusty Krab", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create window\n";
        glfwTerminate();
        return nullptr;
    }
    glfwMakeContextCurrent(window);
    glfwSetKeyCallback(window, keyCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSetCursorPosCallback(window, cursorPosCallback);
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "Failed to init GLAD\n";
        return nullptr;
    }
    std::cout << "OpenGL " << glGetString(GL_VERSION) << " | " << glGetString(GL_RENDERER) << "\n";

    int fbW, fbH;
    glfwGetFramebufferSize(window, &fbW, &fbH);
    glViewport(0, 0, fbW, fbH);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);                                // for see-through parts (clock glass)
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glfwSwapInterval(1);
    return window;
}

// One rectangle, drawn once per button. Its corner is the top left; y goes down.
unsigned int createButtonRectangle()
{
    float buttonVertices[] = {
        // position     // texture coords
        0.0f,  0.0f,    0.0f, 0.0f,
        0.0f, -1.0f,    0.0f, 1.0f,
        1.0f, -1.0f,    1.0f, 1.0f,
        0.0f,  0.0f,    0.0f, 0.0f,
        1.0f, -1.0f,    1.0f, 1.0f,
        1.0f,  0.0f,    1.0f, 0.0f
    };
    unsigned int buttonVAO, buttonVBO;
    glGenVertexArrays(1, &buttonVAO);
    glGenBuffers(1, &buttonVBO);
    glBindVertexArray(buttonVAO);
    glBindBuffer(GL_ARRAY_BUFFER, buttonVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(buttonVertices), buttonVertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
    return buttonVAO;
}

// Draws the camera buttons and, near the entrance door, ENTER on top of everything.
void drawButtons(GLFWwindow* window, Shader& shader, unsigned int rectangle, unsigned int labels[])
{
    glDisable(GL_DEPTH_TEST);
    shader.use();
    shader.setInt("u_Label", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(rectangle);
    int hovered = buttonUnderMouse(window);
    for (int i = 0; i < BUTTON_COUNT; i++) {
        if (!isButtonVisible(i)) continue;
        glm::mat4 transform = glm::translate(glm::mat4(1.0f), glm::vec3(buttonTopLeft(i), 0.0f));
        transform = glm::scale(transform, glm::vec3(BUTTON_SIZE, 1.0f));
        shader.setMat4("u_Transform", transform);
        float highlight = 0.0f;
        if (i == hovered) highlight = 0.25f;
        if (i == currentView) highlight = 0.5f;
        shader.setFloat("u_Highlight", highlight);
        glBindTexture(GL_TEXTURE_2D, labels[i]);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
}

// Room 0: three models to check loading, textures and transparency.
void drawTestScene(Shader& shader, Model& backpack, Model& barrel, Model& clock, float time)
{
    // Each model has its own model matrix with a different translate / rotate / scale.
    glm::mat4 model(1.0f);
    model = glm::translate(model, glm::vec3(-2.5f, 0.0f, 0.0f));
    model = glm::rotate(model, glm::radians(30.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::scale(model, glm::vec3(0.8f));
    shader.setMat4("model", model);
    backpack.Draw(shader);

    model = glm::mat4(1.0f);
    model = glm::translate(model, glm::vec3(0.0f, -1.0f, 0.0f));
    model = glm::rotate(model, time * glm::radians(40.0f), glm::vec3(0.0f, 1.0f, 0.0f)); // animated spin
    model = glm::scale(model, glm::vec3(2.0f));
    shader.setMat4("model", model);
    barrel.Draw(shader);

    model = glm::mat4(1.0f);
    model = glm::translate(model, glm::vec3(2.5f, 0.3f, 0.0f));
    model = glm::rotate(model, glm::radians(-25.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::scale(model, glm::vec3(5.0f));
    shader.setMat4("model", model);
    clock.Draw(shader);
}

int main(int argc, char** argv) {
    // --shot <file.bmp>: render ~2 s, save a screenshot, exit (automated rendering check)
    // --test-missing: also try loading a model that does not exist (error-path check)
    // --room <0|1|2>: room to start in (default 1)
    std::string shotPath;
    bool testMissing = false;
    bool cameraGiven = false;
    int startRoom = 1;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--shot" && i + 1 < argc) shotPath = argv[++i];
        else if (a == "--test-missing") testMissing = true;
        else if (a == "--room" && i + 1 < argc) {
            std::string room = argv[++i];
            if (room == "0") startRoom = 0;
            else if (room == "1") startRoom = 1;
            else if (room == "2") startRoom = 2;
            else std::cerr << "ERROR: --room must be 0, 1 or 2; starting in room 1\n";
        }
        else if (a == "--cam" && i + 5 < argc) { // --cam x y z yaw pitch: fixed viewpoint for screenshots
            camera = Camera(glm::vec3(std::stof(argv[i + 1]), std::stof(argv[i + 2]), std::stof(argv[i + 3])),
                            glm::vec3(0.0f, 1.0f, 0.0f), std::stof(argv[i + 4]), std::stof(argv[i + 5]));
            cameraGiven = true;
            i += 5;
        }
    }
    if (cameraGiven) { // keep the --cam viewpoint
        currentRoom = startRoom;
        freeCamera = true;
        resetPlayer();
    }
    else enterRoom(startRoom);

    GLFWwindow* window = createWindow();
    if (!window) return -1;

    int fbW, fbH; // window size in pixels, updated every frame
    Shader sceneShader("shaders/scene.vert", "shaders/scene.frag");
    Shader buttonShader("shaders/button.vert", "shaders/button.frag");

    unsigned int buttonVAO = createButtonRectangle();
    unsigned int buttonLabels[BUTTON_COUNT] = { // same order as enum View, then ENTER
        TextureFromFile("top.png", "textures/buttons"),
        TextureFromFile("front.png", "textures/buttons"),
        TextureFromFile("side.png", "textures/buttons"),
        TextureFromFile("perspective.png", "textures/buttons"),
        TextureFromFile("enter.png", "textures/buttons")
    };

    // Three test models: OBJ with diffuse+specular maps, glTF single mesh, glTF multi-part with glass.
    Model backpack("models/backpack/backpack.obj");
    Model barrel("models/Barrel_01/Barrel_01_1k.gltf");
    Model clock("models/wall_clock/wall_clock_1k.gltf");
    addMissingTexture(clock, "wall_clock", "models/wall_clock", "wall_clock_glass_roughness.png", 0.4f);
    if (testMissing) {
        Model missing("models/does_not_exist/nothing.obj");
        std::cout << "missing model loaded=" << missing.loaded << " meshes=" << missing.meshes.size() << "\n";
    }

    // Dining room models (the clock is loaded above)
    Model diningFloor("models/rooms/dining_floor.obj");
    Model diningCeiling("models/rooms/dining_ceiling.obj");
    Model diningWallLong("models/rooms/dining_wall_long.obj");
    Model diningWallShort("models/rooms/dining_wall_short.obj");
    Model entranceDoor("models/large_castle_door/large_castle_door_1k.gltf");
    Model table("models/round_wooden_table_02/round_wooden_table_02_1k.gltf");
    Model wineBarrel("models/wine_barrel_01/wine_barrel_01_1k.gltf");
    Model cashierCounter("models/vintage_wooden_drawer_01/vintage_wooden_drawer_01_1k.gltf");
    Model cashRegister("models/CashRegister_01/CashRegister_01_1k.gltf");
    Model menuBoard("models/standing_chalkboard_01/standing_chalkboard_01_1k.gltf");
    Model lamp("models/caged_hanging_light/caged_hanging_light_1k.gltf");
    Model stool("models/wooden_stool_01/wooden_stool_01_1k.gltf");
    Model fish("models/BarramundiFish/BarramundiFish.gltf");
    Model aquarium("models/aquarium_tank/aquarium_tank.obj");

    // Kitchen models
    Model kitchenFloor("models/rooms/kitchen_floor.obj");
    Model kitchenCeiling("models/rooms/kitchen_ceiling.obj");
    Model kitchenWallLong("models/rooms/kitchen_wall_long.obj");
    Model kitchenWallShort("models/rooms/kitchen_wall_short.obj");
    Model stove("models/electric_stove/electric_stove_1k.gltf");
    Model prepCounter("models/metal_office_desk/metal_office_desk_1k.gltf");
    Model cabinet("models/painted_wooden_cabinet/painted_wooden_cabinet_1k.gltf");
    Model jug("models/plastic_bottle_gallon/plastic_bottle_gallon_1k.gltf");
    Model pan("models/brass_pan_01/brass_pan_01_1k.gltf");
    Model spoon("models/wooden_spoon/wooden_spoon_1k.gltf");
    Model pot("models/pot_enamel_01/pot_enamel_01_1k.gltf");
    Model shelf("models/worn_metal_rack/worn_metal_rack_1k.gltf");
    Model cart("models/industrial_storage_cart/industrial_storage_cart_1k.gltf");
    Model fridge("models/CommercialRefrigerator/CommercialRefrigerator.gltf");
    addMissingTexture(fridge, "FridgeGlass", "models/CommercialRefrigerator", "fridge_glass_roughness.png", 0.3f);
    addMissingTexture(fridge, "ChampagneBottles", "models/CommercialRefrigerator", "fridge_glass_roughness.png", 1.0f);

    Model player(PLAYER_MODEL);

    // Room layouts: 1 unit = 1 metre, floor at y = 0, forward is -Z, room centred on the origin.
    // { model, place(position, rotation around Y, scale, rotation around X), room side, interaction, horror movement, half width, bottom }
    // Drawing order matters: glass only shows what was drawn before it, so the models
    // with glass come last, and the clock comes before the aquarium it can be seen through.
    std::vector<SceneObject> diningRoom = { // 10 x 8 m, 3.2 m high
        { &diningFloor,     place(glm::vec3( 0.0f, 0.0f,  0.0f)) },
        { &diningCeiling,   place(glm::vec3( 0.0f, 3.2f,  0.0f)), CEILING },
        { &diningWallLong,  place(glm::vec3( 0.0f, 0.0f, -4.0f)), BACK_WALL },
        { &diningWallLong,  place(glm::vec3( 0.0f, 0.0f,  4.0f), 180.0f), FRONT_WALL },
        { &diningWallShort, place(glm::vec3(-5.0f, 0.0f,  0.0f), 90.0f), LEFT_WALL },
        { &diningWallShort, place(glm::vec3( 5.0f, 0.0f,  0.0f), -90.0f), RIGHT_WALL },

        { &entranceDoor,    place(glm::vec3(0.044f, 0.03f, -3.9f)), ON_BACK_WALL, DOOR, NO_MOVE, 1.0f, 0.0f },
        { &cashierCounter,  place(glm::vec3(3.2f, 0.0f, -1.0f), -90.0f) },
        { &cashRegister,    place(glm::vec3(3.0f, 1.088f, -0.925f), 90.0f) }, // on the counter
        { &menuBoard,       place(glm::vec3(2.0f, 0.0f, -2.9f), -20.0f) },

        // three tables, each with a small barrel and a stool to sit on
        { &table,           place(glm::vec3(-2.2f,  0.0f, -1.2f)) },
        { &wineBarrel,      place(glm::vec3(-2.95f, 0.0f, -1.2f), 0.0f, 0.55f) },
        { &stool,           place(glm::vec3(-1.45f, 0.0f, -1.2f)), FURNITURE, NOT_INTERACTIVE, FLOATING },
        { &table,           place(glm::vec3(-2.2f,  0.0f,  1.8f)) },
        { &wineBarrel,      place(glm::vec3(-2.95f, 0.0f,  1.8f), 0.0f, 0.55f) },
        { &stool,           place(glm::vec3(-1.45f, 0.0f,  1.8f)), FURNITURE, NOT_INTERACTIVE, FLOATING },
        { &table,           place(glm::vec3( 2.4f,  0.0f,  1.8f)) },
        { &wineBarrel,      place(glm::vec3( 3.15f, 0.0f,  1.8f), 0.0f, 0.55f) },
        { &stool,           place(glm::vec3( 1.65f, 0.0f,  1.8f)), FURNITURE, NOT_INTERACTIVE, FLOATING },

        { &wineBarrel,      place(glm::vec3(4.5f, 0.0f, -3.5f)) },            // storage behind the cashier
        { &wineBarrel,      place(glm::vec3(3.7f, 0.0f, -3.5f)) },
        { &lamp,            place(glm::vec3(-2.2f, 3.19f, 0.3f), 90.0f), FURNITURE, NOT_INTERACTIVE, SWINGING_LAMP }, // just below the ceiling
        { &lamp,            place(glm::vec3( 2.4f, 3.19f, 0.3f), 90.0f), FURNITURE, NOT_INTERACTIVE, SWINGING_LAMP },
        { &fish,            place(glm::vec3(-4.6f,  1.1f,  -1.9f), 0.0f, 0.5f) },
        { &fish,            place(glm::vec3(-4.65f, 1.35f, -1.2f), 180.0f, 0.45f) },
        { &fish,            place(glm::vec3(-4.5f,  0.95f, -1.2f), 0.0f, 0.4f) },

        { &clock,           place(glm::vec3(-2.0f, 2.2f, -3.99f), 0.0f, 2.0f), ON_BACK_WALL, CLOCK, NO_MOVE, 0.32f, 1.88f },
        { &aquarium,        place(glm::vec3(-4.6f, 0.0f, -1.5f), 90.0f) }
    };
    std::vector<SceneObject> kitchen = { // 7 x 5 m, 3.2 m high
        { &kitchenFloor,     place(glm::vec3( 0.0f, 0.0f,  0.0f)) },
        { &kitchenCeiling,   place(glm::vec3( 0.0f, 3.2f,  0.0f)), CEILING },
        { &kitchenWallLong,  place(glm::vec3( 0.0f, 0.0f, -2.5f)), BACK_WALL },
        { &kitchenWallLong,  place(glm::vec3( 0.0f, 0.0f,  2.5f), 180.0f), FRONT_WALL },
        { &kitchenWallShort, place(glm::vec3(-3.5f, 0.0f,  0.0f), 90.0f), LEFT_WALL },
        { &kitchenWallShort, place(glm::vec3( 3.5f, 0.0f,  0.0f), -90.0f), RIGHT_WALL },

        { &prepCounter,      place(glm::vec3(0.0f,  0.0f,   -2.0f)) },
        { &jug,              place(glm::vec3(0.45f, 0.788f, -2.15f)), FURNITURE, NOT_INTERACTIVE, FLOATING }, // on the counter
        { &jug,              place(glm::vec3(0.7f,  0.788f, -2.1f)), FURNITURE, NOT_INTERACTIVE, FLOATING },
        // pans and spoons hang on the back wall: 90 degrees around X turns their handles up
        { &pan,              place(glm::vec3(-0.7f,  1.65f, -2.49f), 0.0f, 1.0f, 90.0f), ON_BACK_WALL, NOT_INTERACTIVE, SWINGING_PAN, 0.1f, 1.55f },
        { &pan,              place(glm::vec3(-0.35f, 1.65f, -2.49f), 0.0f, 1.0f, 90.0f), ON_BACK_WALL, NOT_INTERACTIVE, SWINGING_PAN, 0.1f, 1.55f },
        { &spoon,            place(glm::vec3( 0.0f,  1.8f,  -2.48f), 0.0f, 1.0f, 90.0f), ON_BACK_WALL, NOT_INTERACTIVE, SWINGING_SPOON, 0.05f, 1.72f },
        { &spoon,            place(glm::vec3( 0.25f, 1.8f,  -2.48f), 0.0f, 1.0f, 90.0f), ON_BACK_WALL, NOT_INTERACTIVE, SWINGING_SPOON, 0.05f, 1.72f },
        { &pan,              place(glm::vec3( 0.6f,  1.65f, -2.49f), 0.0f, 1.0f, 90.0f), ON_BACK_WALL, NOT_INTERACTIVE, SWINGING_PAN, 0.1f, 1.55f },

        { &stove,            place(glm::vec3(-3.15f,  0.0f,   -1.2f), 90.0f) },
        { &pot,              place(glm::vec3(-3.004f, 0.859f, -1.075f), 90.0f), FURNITURE, POT }, // on the front-left burner
        { &cabinet,          place(glm::vec3(-3.2f,   0.0f,   -0.2f), 90.0f) },
        { &shelf,            place(glm::vec3( 3.15f,  0.0f,   -0.2f), -90.0f) },
        { &cart,             place(glm::vec3( 2.9f,   0.0f,    1.4f), 90.0f) },

        { &fridge,           place(glm::vec3(3.0f, 0.0f, -1.4f), -90.0f), FURNITURE, FRIDGE }
    };

    float startTime = (float)glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        float currentFrame = (float)glfwGetTime();
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        if (horrorMode) horrorTime += glm::min(deltaTime, 0.1f);
        processInput(window);

        glClearColor(0.05f, 0.08f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        sceneShader.use();
        if (freeCamera) setLights(sceneShader); // room 0 and --cam use the test lights
        else setRoomLights(sceneShader);

        glfwGetFramebufferSize(window, &fbW, &fbH);
        float aspect = (fbH > 0) ? (float)fbW / (float)fbH : 1.0f;
        glm::mat4 projection = getProjection(aspect);
        glm::mat4 view = camera.GetViewMatrix();
        if (horrorMode && !freeCamera) view = shakeMatrix() * view;
        sceneShader.setMat4("projection", projection);
        sceneShader.setMat4("view", view);

        if (currentRoom == 0) {
            drawTestScene(sceneShader, backpack, barrel, clock, currentFrame);
        }
        // first person: we are the player; during an interaction the player would block the view
        else if (freeCamera || (stage == NO_INTERACTION && (currentView != PERSPECTIVE_VIEW || !firstPerson))) {
            // The player is drawn before the room, so it can be seen through the glass models.
            // The model faces -Z, which is yaw -90.
            sceneShader.setMat4("model", place(playerPosition, -(playerYaw + 90.0f), PLAYER_SCALE));
            player.Draw(sceneShader);
        }
        if (currentRoom == 1) drawRoom(diningRoom, sceneShader);
        if (currentRoom == 2) drawRoom(kitchen, sceneShader);

        if (!freeCamera && stage == NO_INTERACTION) { // buttons, on top of everything
            drawButtons(window, buttonShader, buttonVAO, buttonLabels);
        }

        if (!shotPath.empty() && currentFrame - startTime > 2.0f) {
            bool ok = saveScreenshotBMP(shotPath, fbW, fbH);
            std::cout << (ok ? "screenshot saved: " : "screenshot FAILED: ") << shotPath << "\n";
            glfwSetWindowShouldClose(window, true);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    return 0;
}
