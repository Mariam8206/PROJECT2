// The Haunted Krusty Krab - DMET502 Project 2
// Room 1: dining room. Room 2: kitchen.
// Base: model-loading template main.cpp (window, callbacks, camera) + Lab 5 6_multiple_lights light uniforms.
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "camera.h"
#include "shader.h"
#include "model.h"

const int SCR_WIDTH = 1280, SCR_HEIGHT = 720;

Camera camera; // placed by updateCamera() every frame

int currentRoom = 1; // 1 = dining room, 2 = kitchen

// Player model, movement and camera distances
const char* PLAYER_MODEL = "models/player_placeholder/player.obj";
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
enum InteractiveObject { NOT_INTERACTIVE = -1, DOOR, CLOCK, FRIDGE, POT, REGISTER, LAMP, CABINET, DRAWER, INTERACTIVE_COUNT };
enum Stage { NO_INTERACTION, CAMERA_IN, ANIMATING, CAMERA_OUT };

struct Interaction {
    int room;
    glm::vec3 position;       // the point the player must be near and face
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
    { 2, glm::vec3(-3.0f, 0.95f, -1.08f), 1.2f, 20.0f, glm::vec3(-2.66f, 1.0f,  -1.075f), glm::vec3(-3.0f, 0.97f, -1.075f), 2.5f }, // pot (leaves room for the lifted lid)
    { 1, glm::vec3( 3.29f, 1.16f, -0.94f), 1.6f, 30.0f, glm::vec3( 3.95f, 1.45f, -0.94f),  glm::vec3( 3.3f, 1.2f, -0.94f),  2.5f }, // cash register (camera behind the counter: the drawer opens towards the cashier)
    { 1, glm::vec3(-2.2f, 2.8f,   0.3f),  2.0f, 30.0f, glm::vec3(-2.2f,  2.05f,  1.35f),  glm::vec3(-2.2f, 2.75f,  0.3f),   2.5f }, // left hanging lamp
    { 2, glm::vec3(-2.95f, 0.6f,  -0.2f), 1.5f, 30.0f, glm::vec3(-1.5f,  1.0f,  -0.2f),   glm::vec3(-3.0f, 0.55f, -0.2f),   2.5f }, // cabinet doors
    { 2, glm::vec3( 0.72f, 0.63f, -1.55f), 1.5f, 30.0f, glm::vec3( 1.3f,  1.25f, -0.55f),  glm::vec3( 0.72f, 0.6f, -1.55f),  2.5f }  // prep-counter drawer
};

// Each Interaction row has seven fields: room, point to stand near, range, half-angle, 
// camera position, camera target, animation length.
// { 1, vec3(0,1.5,-3.9), 2.5f, 35.0f, vec3(-1.4,1.5,-2.2), vec3(-0.2,1.5,-3.5), 2.5f }
// This reads: in room 1, stand within 2.5 m of the door and face within 35° of it. 
// The camera then flies to (−1.4, 1.5, −2.2), looks at (−0.2, 1.5, −3.5), and the 
// animation lasts 2.5 s.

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

// Entrance door: E opens and closes it (normal interaction).
const float DOOR_OPEN_ANGLE = 80.0f;   // degrees

// Furniture boxes on the floor (sizes measured from the models, in metres).
// Every box stops the player from walking through that furniture (hitsFurniture).
struct Obstacle { int room; float minX, maxX, minZ, maxZ; };
const Obstacle obstacles[] = {
    { 1,  1.45f,  2.57f, -3.41f, -2.38f }, // menu board
    { 1,  2.63f,  3.64f, -1.86f, -0.14f }, // cashier counter
    { 1, -1.01f,  1.01f, -3.98f, -3.69f }, // entrance door
    { 1, -2.60f, -1.80f, -1.60f, -0.80f }, // table, back left
    { 1, -2.60f, -1.80f,  1.40f,  2.20f }, // table, front left
    { 1,  2.00f,  2.80f,  1.40f,  2.20f }, // table, front right
    { 1, -3.15f, -2.75f, -1.40f, -0.99f }, // small barrel, back left
    { 1, -3.15f, -2.75f,  1.60f,  2.01f }, // small barrel, front left
    { 1,  2.95f,  3.35f,  1.60f,  2.01f }, // small barrel, front right
    { 1, -1.66f, -1.24f, -1.42f, -0.98f }, // stool, back left
    { 1, -1.66f, -1.24f,  1.58f,  2.02f }, // stool, front left
    { 1,  1.44f,  1.86f,  1.58f,  2.02f }, // stool, front right
    { 1,  3.33f,  4.87f, -3.87f, -3.11f }, // two storage barrels behind the cashier
    { 2, -3.48f, -2.87f, -0.80f,  0.40f }, // cabinet
    { 2,  2.85f,  3.45f, -0.66f,  0.26f }, // shelf
    { 2,  2.35f,  3.45f,  0.60f,  2.20f }, // cart
    { 2, -1.00f,  1.00f, -2.47f, -1.52f }, // prep counter
    { 2, -3.45f, -2.80f, -1.45f, -0.95f }, // stove (the pot sits on it)
    { 2,  2.52f,  3.46f, -1.86f, -1.01f }  // fridge
};

//time calculation
float deltaTime = 0.0f, lastFrame = 0.0f;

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
    if (currentView == PERSPECTIVE_VIEW || stage != NO_INTERACTION)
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
// in the top-left corner.
const int BUTTON_COUNT = 4;
const glm::vec2 BUTTON_SIZE(0.22f, 0.095f);

glm::vec2 buttonTopLeft(int button)
{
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
        glm::vec2 corner = buttonTopLeft(i);
        if (x >= corner.x && x <= corner.x + BUTTON_SIZE.x && y <= corner.y && y >= corner.y - BUTTON_SIZE.y)
            return i;
    }
    return -1;
}

// True if the player, standing at `position`, would overlap a piece of furniture in the current room.
// The player is a square PLAYER_HALF_WIDTH from the centre to each side, so we compare its edges
// with the box's edges, the same way buttonUnderMouse() compares the mouse with a button (Lab 3).
bool hitsFurniture(glm::vec3 position)
{
    for (const Obstacle& o : obstacles) {
        if (o.room != currentRoom) continue;
        bool overlapX = position.x + PLAYER_HALF_WIDTH > o.minX && position.x - PLAYER_HALF_WIDTH < o.maxX;
        bool overlapZ = position.z + PLAYER_HALF_WIDTH > o.minZ && position.z - PLAYER_HALF_WIDTH < o.maxZ;
        if (overlapX && overlapZ) return true;
    }
    return false;
}

// WASD walks, the arrow keys turn the view.
void movePlayer(GLFWwindow* window)
{
    float time = glm::min(deltaTime, 0.1f); // a very long frame (loading, lag) must not cause a jump

    if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS) playerYaw -= TURN_SPEED * time;
    if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS) playerYaw += TURN_SPEED * time;
    if (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS) viewPitch += TURN_SPEED * time;
    if (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS) viewPitch -= TURN_SPEED * time;
    if (firstPerson) viewPitch = glm::clamp(viewPitch, -89.0f, 89.0f); // Lab 4 clampPitch
    else viewPitch = glm::clamp(viewPitch, -50.0f, 30.0f);              // third person: stay between floor and ceiling

    glm::vec3 forward = playerForward();
    glm::vec3 right = glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 direction(0.0f);
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) direction += forward;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) direction -= forward;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) direction += right;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) direction -= right;
    if (glm::length(direction) > 0.01f) { // normalize: walking diagonally is not faster
        glm::vec3 step = glm::normalize(direction) * PLAYER_SPEED * time;

        // Furniture: the x part and the z part of the step are tried separately, and each one is
        // only taken if it does not walk into furniture. So the player slides along furniture.
        glm::vec3 next = playerPosition + glm::vec3(step.x, 0.0f, 0.0f);
        if (!hitsFurniture(next)) playerPosition = next;
        next = playerPosition + glm::vec3(0.0f, 0.0f, step.z);
        if (!hitsFurniture(next)) playerPosition = next;
    }

    // Room boundaries: x and z are limited separately, so the player slides along the walls.
    glm::vec2 limit = roomHalfSize() - PLAYER_HALF_WIDTH;
    playerPosition.x = glm::clamp(playerPosition.x, -limit.x, limit.x);
    playerPosition.z = glm::clamp(playerPosition.z, -limit.y, limit.y);
}

// Finds the nearest interactive object that is close enough and in front of the player.
int findInteraction()
{
    int nearest = NOT_INTERACTIVE;
    float nearestDistance = 0.0f;
    for (int i = 0; i < INTERACTIVE_COUNT; i++) {
        if (interactions[i].room != currentRoom) continue;
        // only the objects in the current room are considered. Ignore objects in the other.

        glm::vec3 toObject = interactions[i].position - playerPosition; // vector from player to object
        toObject.y = 0.0f; // distance and angle are measured on the floor (how close the player stands)
        float distance = glm::length(toObject);
        if (distance > interactions[i].maxDistance || distance < 0.01f) continue; // too far or too close

        // The dot product of two unit vectors is the cosine of the angle between them (Lab 5 spotlight)
        float cosAngle = glm::dot(playerForward(), toObject / distance); // toObject / distance is the unit vector from the player to the object (length=1)
        // 1 = facing it, 0 = perpendicular, -1 = facing away. The player must be within the half-angle of the object.
        if (cosAngle < glm::cos(glm::radians(interactions[i].maxAngle))) continue;

        if (nearest == NOT_INTERACTIVE || distance < nearestDistance) {
            nearest = i;
            nearestDistance = distance;
        }
        // If two objects are equally close, the one the player faces more directly is chosen.
    }
    return nearest;
}

// E key
void startInteraction()
{
    if (stage != NO_INTERACTION) return;
    // If the player is already interacting, E does nothing. The interaction ends automatically when the animation finishes.

    int nearest = findInteraction();
    if (nearest == NOT_INTERACTIVE) return;
    // If the player is not near any object, E does nothing.

    activeObject = nearest;
    stage = CAMERA_IN;
    stageTime = 0.0f;
    // The camera will fly to the object, then the object will animate, then the camera will fly back.
}

// Also used to cancel. Parts only move while ANIMATING, so the object is back to its original state.
void endInteraction()
{
    activeObject = NOT_INTERACTIVE;
    stage = NO_INTERACTION;
    stageTime = 0.0f;
}

// Runs every frame of an interaction instead of movePlayer() and updateCamera().
// It never changes the player or the current view, so normal navigation continues exactly where it stopped.
void updateInteraction()
{
    const Interaction& object = interactions[activeObject];
    // stageTime is the time since the current stage started. It is incremented by deltaTime, but a very long frame (loading, lag) must not cause a jump.
    stageTime += glm::min(deltaTime, 0.1f);
    // stageLength is the length of the current stage. The camera flies in and out in CAMERA_TRAVEL_TIME seconds, and the animation lasts object.duration seconds.
    float stageLength = (stage == ANIMATING) ? object.duration : CAMERA_TRAVEL_TIME;
    // The stage has finished.
    if (stageTime >= stageLength) {
        if (stage == CAMERA_OUT) {
            endInteraction();
            updateCamera();
            return;
        }
        // The next stage starts immediately, so the camera flies in, then the animation plays, then the camera flies out.
        if (stage == CAMERA_IN) stage = ANIMATING;
        else stage = CAMERA_OUT;
        // Reset the stage time.
        stageTime = 0.0f;
    }

    // 0 = navigation camera, 1 = close-up
    // The camera moves from the navigation position to the close-up position and back.
    float closeUp = 1.0f;
    if (stage == CAMERA_IN) closeUp = stageTime / CAMERA_TRAVEL_TIME;
    // The camera moves from the navigation position to the close-up position.
    if (stage == CAMERA_OUT) closeUp = 1.0f - stageTime / CAMERA_TRAVEL_TIME;
    // The camera moves from the close-up position back to the navigation position.

    usePerspectiveCamera();
    // The camera flies to the object, looks at it, and then flies back. The player is not moved.
    glm::vec3 position = glm::mix(camera.Position, object.cameraPosition, closeUp);
    // The camera looks at the object, so the target is the object position plus its cameraTarget offset.
    glm::vec3 target = glm::mix(camera.Position + camera.Front * CAMERA_DISTANCE, object.cameraTarget, closeUp);

    // Lab 4 lookAt: the camera looks from position towards target (GetViewMatrix uses Position, Front, Up)
    camera.Position = position;
    camera.Front = glm::normalize(target - position);
    camera.Up = glm::vec3(0.0f, 1.0f, 0.0f);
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
    currentRoom = room;
    resetPlayer();
    updateCamera();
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

// One action per key press (GLFW_PRESS: once per press, as in Lab 3)
void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_1) enterRoom(1);
    if (key == GLFW_KEY_2) enterRoom(2);
    if (key == GLFW_KEY_E) startInteraction();
    if (key == GLFW_KEY_Z) directionalLevel = nextLevel(directionalLevel);
    if (key == GLFW_KEY_X) pointLevel = nextLevel(pointLevel);
    if (key == GLFW_KEY_C) spotLevel = nextLevel(spotLevel);
    if (key == GLFW_KEY_H) {
        horrorMode = !horrorMode;
        horrorTime = 0.0f;
    }
    if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F4) pressButton(key - GLFW_KEY_F1);
}

// Runs every frame: either an interaction plays, or the player walks and the camera follows.
void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    if (stage != NO_INTERACTION) {
        updateInteraction();
        return;
    }
    movePlayer(window);
    updateCamera();
}

// Left click on a button (Lab 3 mouse callback)
void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods)
{
    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) return;

    int clickedButton = buttonUnderMouse(window);
    if (clickedButton != -1) pressButton(clickedButton);
}

void framebufferSizeCallback(GLFWwindow* window, int width, int height)
{
    glViewport(0, 0, width, height);
}

// Lights of the dining room and kitchen (Lab 5 6_multiple_lights uniforms).
// Every field of every light is set: an unset point light has constant = 0, which divides by zero in the attenuation.
// Every colour is multiplied by its light's level, so level 0 switches that light off completely.
void setRoomLights(Shader& shader)
{
    shader.setVec3("viewPos", camera.Position);
    shader.setFloat("material.shininess", 32.0f);

    // Horror mode changes these copies, never the Z, X and C levels (Lab 5 3_materials: light changing with sin(time))
    float directional = directionalLevel, point = pointLevel, spot = spotLevel;
    if (horrorMode) {
        directional *= 0.35f;
        point *= 0.55f + 0.2f * glm::sin(6.0f * horrorTime); // pulsing flicker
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
        // interaction: the left lamp turns on (brighter and whiter) and back, with partMovement's 0 -> 1 -> 0 curve
        // LAMP interaction (colour/light change, no moving part): point light 0 is the left lamp.
        // Same 0 -> 1 -> 0 sin curve as partMovement, so it ends exactly at its normal colour.
        // color[] is rebuilt every frame, so nothing has to be reset afterwards.
        if (stage == ANIMATING && activeObject == LAMP) {
            float on = glm::sin(glm::radians(180.0f * stageTime / interactions[LAMP].duration));
            // mix: up to halfway towards white (whiter light); then up to 4x brighter at the peak
            color[0] = glm::mix(color[0], glm::vec3(1.0f), 0.5f * on) * (1.0f + 3.0f * on);
        }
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

// Gives an image texture to the parts called `partName` that have none (the champagne bottles).
// Parts that already have a colour image, such as the bottle labels, are left alone.
void addMissingTexture(Model& model, const std::string& partName,
                       const std::string& folder, const std::string& imageFile)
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
            partsChanged++;
        }
    }

    if (partsChanged == 0)
        std::cerr << "ERROR: no untextured part named '" << partName << "' was found\n";
}

// Deletes the part called `partName` that has no image texture (the clock's glass cover, the fridge's window).
// Glass would need blending to be see-through, so these parts are simply not drawn.
void removeUntexturedPart(Model& model, const std::string& partName)
{
    for (size_t i = 0; i < model.meshes.size(); i++) {
        if (model.meshes[i].name == partName && model.meshes[i].textures.empty()) {
            model.meshes.erase(model.meshes.begin() + i);
            return;
        }
    }
    std::cerr << "ERROR: no untextured part named '" << partName << "' was found\n";
}

// Which part of the room an object belongs to (see isHidden)
enum RoomSide { FURNITURE, CEILING, BACK_WALL, FRONT_WALL, LEFT_WALL, RIGHT_WALL, ON_BACK_WALL };

// How an object moves on its own in horror mode (see horrorMovement)
enum HorrorMove { NO_MOVE, FLOATING, SWINGING_LAMP };

// One model placed in a room. The same model can be placed several times.
struct SceneObject {
    Model* model;
    glm::mat4 transform;
    int side = FURNITURE;
    int interactive = NOT_INTERACTIVE;
    int horrorMove = NO_MOVE;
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
    glm::vec2 room = roomHalfSize();
    if (object.side == CEILING) return camera.Position.y > ROOM_HEIGHT;
    if (object.side == BACK_WALL) return camera.Position.z < -room.y;
    if (object.side == FRONT_WALL) return camera.Position.z > room.y;
    if (object.side == LEFT_WALL) return camera.Position.x < -room.x;
    if (object.side == RIGHT_WALL) return camera.Position.x > room.x;

    // Door, clock, pans and spoons hang on the back wall, so they are skipped with it:
    // otherwise they would float in the air, seen from behind.
    if (object.side == ON_BACK_WALL) return camera.Position.z < -room.y;
    return false;
}

// need to rotate around the door's hinges.
glm::mat4 rotateAround(glm::vec3 pivot, float degrees, glm::vec3 axis)
{
    glm::mat4 matrix = glm::translate(glm::mat4(1.0f), pivot);
    // return to original position after rotation.
    matrix = glm::rotate(matrix, glm::radians(degrees), axis);
    // rotate around the pivot point (hinge), not the origin.
    return glm::translate(matrix, -pivot);
    // translate to the pivot (hinge).
    // order is reversed because the last transformation is applied first.
}

// Extra movement of one part (by its name from the model file) of the object being animated.
// drawRoom only calls this while ANIMATING. The pivots are hinge points in the model's own
// coordinates, because drawMovingObject applies this before the object's room transform.
glm::mat4 partMovement(const std::string& part)
{
    glm::vec3 yAxis(0.0f, 1.0f, 0.0f), zAxis(0.0f, 0.0f, 1.0f);
    float progress = stageTime / interactions[activeObject].duration; // 0 to 1 through the animation
    // sin over 0..180 degrees: 0 -> 1 -> 0. Opens, then closes, and always ends at exactly 0,
    // so every object is back in its initial state when the animation finishes.
    float open = glm::sin(glm::radians(180.0f * progress));

    // ROTATION - entrance door: each leaf turns on its own hinge; opposite signs swing them apart
    if (part == "large_castle_door_left") return rotateAround(glm::vec3(-0.987f, 0.0f, 0.022f), -DOOR_OPEN_ANGLE * open, yAxis);
    if (part == "large_castle_door_right") return rotateAround(glm::vec3(0.896f, 0.0f, 0.021f), DOOR_OPEN_ANGLE * open, yAxis);

    // ROTATION - clock hands: the clock's origin is its centre, so a plain rotate about z (out of
    // the face) is enough. Minus = clockwise. Whole turns (12, 6, 1), so the hands end where they began.
    if (part == "wall_clock_second_hand") return glm::rotate(glm::mat4(1.0f), glm::radians(-360.0f * 12.0f * progress), zAxis);
    if (part == "wall_clock_minute_hand") return glm::rotate(glm::mat4(1.0f), glm::radians(-360.0f * 6.0f * progress), zAxis);
    if (part == "wall_clock_hours_hand") return glm::rotate(glm::mat4(1.0f), glm::radians(-360.0f * progress), zAxis);

    // ROTATION - fridge: outer and inner door parts share one hinge, so they move as one door (100 degrees)
    if (part == "FridgeDoor" || part == "FridgeDoorInner")
        return rotateAround(glm::vec3(0.376f, 0.0f, 0.429f), 100.0f * open, yAxis);

    // TRANSLATION - pot lid lifts 6 cm and comes back down
    if (part == "pot_enamel_01_lid")
        return glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.06f * open, 0.0f));

    // TRANSLATION - the model's drawer stands open: it slides shut 18 cm and springs open again
    if (part == "CashRegister_011_drawer")
        return glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -0.18f * open));

    // ROTATION - cabinet doors: hinges on the outer edges, both open outwards (90 degrees)
    if (part == "painted_wooden_cabinet_door_01") return rotateAround(glm::vec3(-0.568f, 0.0f, 0.211f), -90.0f * open, yAxis);
    if (part == "painted_wooden_cabinet_door_02") return rotateAround(glm::vec3(0.568f, 0.0f, 0.211f), 90.0f * open, yAxis);

    // TRANSLATION - prep-counter drawer slides out 30 cm and back
    if (part == "metal_office_desk_drawer_01")
        return glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 0.3f * open));

    // (The lamp has no moving part: its light changes in setRoomLights with the same sin curve.)
    return glm::mat4(1.0f); // every other part stays still (identity = no change)
}

// Same as Model::Draw, but each part is drawn with its own matrix.
// Right to left on a vertex: partMovement moves the part in the model's own coordinates
// (e.g. a door leaf on its hinge), then object.transform places the whole model in the room.
// object.transform itself is never changed, so nothing has to be undone afterwards.
void drawMovingObject(SceneObject& object, Shader& shader)
{
    for (Mesh& mesh : object.model->meshes) {
        shader.setMat4("model", object.transform * partMovement(mesh.name));
        mesh.Draw(shader);
    }
}

// Extra movement of a whole object in horror mode, in the model's own coordinates.
glm::mat4 horrorMovement(int move)
{
    if (move == FLOATING) { // rises up to 20 cm and turns around its own centre
        float height = 0.1f - 0.1f * glm::cos(horrorTime);
        glm::mat4 matrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, height, 0.0f));
        return glm::rotate(matrix, glm::radians(30.0f * horrorTime), glm::vec3(0.0f, 1.0f, 0.0f));
    }
    // the lamp's origin is where it hangs from the ceiling, so a plain rotation swings it (Lab 4)
    if (move == SWINGING_LAMP) return glm::rotate(glm::mat4(1.0f), glm::radians(6.0f * glm::sin(2.0f * horrorTime)), glm::vec3(1.0f, 0.0f, 0.0f));
    return glm::mat4(1.0f);
}

void drawRoom(std::vector<SceneObject>& room, Shader& shader)
{
    for (SceneObject& object : room) {
        if (isHidden(object)) continue;
        bool isActive = stage == ANIMATING && object.interactive == activeObject;
        if (isActive) {
            drawMovingObject(object, shader);
            continue;
        }
        glm::mat4 transform = object.transform; // a copy: the original is never changed
        if (horrorMode) transform = transform * horrorMovement(object.horrorMove);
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
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "Failed to init GLAD\n";
        return nullptr;
    }

    int fbW, fbH;
    glfwGetFramebufferSize(window, &fbW, &fbH);
    glViewport(0, 0, fbW, fbH);
    glEnable(GL_DEPTH_TEST);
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

// Draws the camera buttons on top of everything.
void drawButtons(GLFWwindow* window, Shader& shader, unsigned int rectangle, unsigned int labels[])
{
    glDisable(GL_DEPTH_TEST);
    shader.use();
    shader.setInt("u_Label", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(rectangle);
    int hovered = buttonUnderMouse(window);
    for (int i = 0; i < BUTTON_COUNT; i++) {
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

int main() {
    enterRoom(1);

    GLFWwindow* window = createWindow();
    if (!window) return -1;

    int fbW, fbH; // window size in pixels, updated every frame
    Shader sceneShader("shaders/scene.vert", "shaders/scene.frag");
    Shader buttonShader("shaders/button.vert", "shaders/button.frag");

    unsigned int buttonVAO = createButtonRectangle();
    unsigned int buttonLabels[BUTTON_COUNT] = { // same order as enum View
        TextureFromFile("top.png", "textures/buttons"),
        TextureFromFile("front.png", "textures/buttons"),
        TextureFromFile("side.png", "textures/buttons"),
        TextureFromFile("perspective.png", "textures/buttons")
    };

    // Dining room models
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
    Model clock("models/wall_clock/wall_clock_1k.gltf");
    removeUntexturedPart(clock, "wall_clock"); // glass cover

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
    removeUntexturedPart(fridge, "FridgeGlass"); // door window
    addMissingTexture(fridge, "ChampagneBottles", "models/CommercialRefrigerator", "fridge_glass_roughness.png");

    Model player(PLAYER_MODEL);

    // Room layouts: 1 unit = 1 metre, floor at y = 0, forward is -Z, room centred on the origin.
    // { model, place(position, rotation around Y, scale, rotation around X), room side, interaction, horror movement }
    std::vector<SceneObject> diningRoom = { // 10 x 8 m, 3.2 m high
        { &diningFloor,     place(glm::vec3( 0.0f, 0.0f,  0.0f)) },
        { &diningCeiling,   place(glm::vec3( 0.0f, 3.2f,  0.0f)), CEILING },
        { &diningWallLong,  place(glm::vec3( 0.0f, 0.0f, -4.0f)), BACK_WALL },
        { &diningWallLong,  place(glm::vec3( 0.0f, 0.0f,  4.0f), 180.0f), FRONT_WALL },
        { &diningWallShort, place(glm::vec3(-5.0f, 0.0f,  0.0f), 90.0f), LEFT_WALL },
        { &diningWallShort, place(glm::vec3( 5.0f, 0.0f,  0.0f), -90.0f), RIGHT_WALL },

        { &entranceDoor,    place(glm::vec3(0.044f, 0.03f, -3.9f)), ON_BACK_WALL, DOOR, NO_MOVE },
        { &cashierCounter,  place(glm::vec3(3.2f, 0.0f, -1.0f), -90.0f) },
        { &cashRegister,    place(glm::vec3(3.0f, 1.088f, -0.925f), 90.0f), FURNITURE, REGISTER }, // on the counter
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
        { &lamp,            place(glm::vec3(-2.2f, 3.19f, 0.3f), 90.0f), FURNITURE, LAMP, SWINGING_LAMP }, // just below the ceiling
        { &lamp,            place(glm::vec3( 2.4f, 3.19f, 0.3f), 90.0f), FURNITURE, NOT_INTERACTIVE, SWINGING_LAMP },

        { &clock,           place(glm::vec3(-2.0f, 2.2f, -3.99f), 0.0f, 2.0f), ON_BACK_WALL, CLOCK, NO_MOVE }
    };
    std::vector<SceneObject> kitchen = { // 7 x 5 m, 3.2 m high
        { &kitchenFloor,     place(glm::vec3( 0.0f, 0.0f,  0.0f)) },
        { &kitchenCeiling,   place(glm::vec3( 0.0f, 3.2f,  0.0f)), CEILING },
        { &kitchenWallLong,  place(glm::vec3( 0.0f, 0.0f, -2.5f)), BACK_WALL },
        { &kitchenWallLong,  place(glm::vec3( 0.0f, 0.0f,  2.5f), 180.0f), FRONT_WALL },
        { &kitchenWallShort, place(glm::vec3(-3.5f, 0.0f,  0.0f), 90.0f), LEFT_WALL },
        { &kitchenWallShort, place(glm::vec3( 3.5f, 0.0f,  0.0f), -90.0f), RIGHT_WALL },

        { &prepCounter,      place(glm::vec3(0.0f,  0.0f,   -2.0f)), FURNITURE, DRAWER },
        { &jug,              place(glm::vec3(0.45f, 0.788f, -2.15f)), FURNITURE, NOT_INTERACTIVE, FLOATING }, // on the counter
        { &jug,              place(glm::vec3(0.7f,  0.788f, -2.1f)), FURNITURE, NOT_INTERACTIVE, FLOATING },
        // pans and spoons hang on the back wall: 90 degrees around X turns their handles up
        { &pan,              place(glm::vec3(-0.7f,  1.65f, -2.49f), 0.0f, 1.0f, 90.0f), ON_BACK_WALL },
        { &pan,              place(glm::vec3(-0.35f, 1.65f, -2.49f), 0.0f, 1.0f, 90.0f), ON_BACK_WALL },
        { &spoon,            place(glm::vec3( 0.0f,  1.8f,  -2.48f), 0.0f, 1.0f, 90.0f), ON_BACK_WALL },
        { &spoon,            place(glm::vec3( 0.25f, 1.8f,  -2.48f), 0.0f, 1.0f, 90.0f), ON_BACK_WALL },
        { &pan,              place(glm::vec3( 0.6f,  1.65f, -2.49f), 0.0f, 1.0f, 90.0f), ON_BACK_WALL },

        { &stove,            place(glm::vec3(-3.15f,  0.0f,   -1.2f), 90.0f) },
        { &pot,              place(glm::vec3(-3.004f, 0.859f, -1.075f), 90.0f), FURNITURE, POT }, // on the front-left burner
        { &cabinet,          place(glm::vec3(-3.2f,   0.0f,   -0.2f), 90.0f), FURNITURE, CABINET },
        { &shelf,            place(glm::vec3( 3.15f,  0.0f,   -0.2f), -90.0f) },
        { &cart,             place(glm::vec3( 2.9f,   0.0f,    1.4f), 90.0f) },

        { &fridge,           place(glm::vec3(3.0f, 0.0f, -1.4f), -90.0f), FURNITURE, FRIDGE }
    };

    while (!glfwWindowShouldClose(window)) {
        float currentFrame = (float)glfwGetTime();
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        if (horrorMode) horrorTime += glm::min(deltaTime, 0.1f);
        processInput(window);

        glClearColor(0.05f, 0.08f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        sceneShader.use();
        setRoomLights(sceneShader);

        glfwGetFramebufferSize(window, &fbW, &fbH);
        float aspect = (fbH > 0) ? (float)fbW / (float)fbH : 1.0f;
        glm::mat4 projection = getProjection(aspect);
        glm::mat4 view = camera.GetViewMatrix();
        if (horrorMode) view = shakeMatrix() * view;
        sceneShader.setMat4("projection", projection);
        sceneShader.setMat4("view", view);

        // first person: we are the player; during an interaction the player would block the view
        if (stage == NO_INTERACTION && (currentView != PERSPECTIVE_VIEW || !firstPerson)) {
            // The model faces -Z, which is yaw -90.
            sceneShader.setMat4("model", place(playerPosition, -(playerYaw + 90.0f)));
            player.Draw(sceneShader);
        }
        if (currentRoom == 1) drawRoom(diningRoom, sceneShader);
        if (currentRoom == 2) drawRoom(kitchen, sceneShader);

        if (stage == NO_INTERACTION) { // buttons, on top of everything
            drawButtons(window, buttonShader, buttonVAO, buttonLabels);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    return 0;
}
