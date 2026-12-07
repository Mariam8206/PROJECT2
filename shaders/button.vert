#version 430 core
// On-screen button: a flat rectangle placed directly in screen coordinates (Lab 3).
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoords;

out vec2 TexCoords;

uniform mat4 u_Transform;

void main()
{
    gl_Position = u_Transform * vec4(aPos, 0.0, 1.0);
    TexCoords = aTexCoords;
}
