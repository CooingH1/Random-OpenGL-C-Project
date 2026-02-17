#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aColor;
layout (location = 2) in vec3 aNormal;

out vec3 ourColor;
out vec3 Normal;
out vec3 FragPos;

void main()
{
    // Používáme objektový prostor (žádné matice zde, zachovává kompatibilitu se souèasným kódem).
    gl_Position = vec4(aPos, 1.0);
    ourColor = aColor;
    Normal = normalize(aNormal);
    FragPos = aPos;
}