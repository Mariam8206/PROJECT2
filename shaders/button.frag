#version 430 core
in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D u_Label;
uniform float u_Highlight;

void main()
{
    vec3 label = texture(u_Label, TexCoords).rgb;
    FragColor = vec4(mix(label, vec3(1.0, 0.85, 0.2), u_Highlight), 1.0);
}
