#version 430 core
// Shows the button's label image; u_Highlight mixes in yellow (Lab 3).
in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D u_Label;
uniform float u_Highlight; // 0 = normal, higher = more yellow

void main()
{
    vec3 label = texture(u_Label, TexCoords).rgb;
    FragColor = vec4(mix(label, vec3(1.0, 0.85, 0.2), u_Highlight), 1.0);
}
