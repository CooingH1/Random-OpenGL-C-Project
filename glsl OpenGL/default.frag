#version 330 core
in vec3 ourColor;
in vec3 Normal;
in vec3 FragPos;

out vec4 FragColor;

// Konstantní svìtlo v objektovém prostoru (mùžete nahradit uniformami pro dynamiku)
const vec3 lightDir = normalize(vec3(0.5, 1.0, 0.3));
const vec3 lightColor = vec3(1.0, 1.0, 1.0);
const vec3 viewDir = normalize(vec3(0.0, 0.0, 1.0));

void main()
{
    vec3 N = normalize(Normal);

    // Ambient
    vec3 ambient = 0.12 * ourColor;

    // Diffuse
    float diff = max(dot(N, normalize(lightDir)), 0.0);
    vec3 diffuse = diff * ourColor * lightColor;

    // Specular (Blinn-Phong)
    vec3 V = viewDir;
    vec3 L = normalize(lightDir);
    vec3 H = normalize(L + V);
    float specFactor = pow(max(dot(N, H), 0.0), 32.0);
    vec3 specular = specFactor * lightColor * 0.3;

    vec3 color = ambient + diffuse + specular;
    FragColor = vec4(color, 1.0);
}