#ifndef MESH_H
#define MESH_H

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <string>
#include <vector>

#include "shader.h"

struct Vertex {
    glm::vec3 Position;
    glm::vec3 Normal;
    glm::vec2 TexCoords;
};

struct Texture {
    unsigned int id;
    std::string type;
    std::string path;
};

inline unsigned int SolidTexture(unsigned char level)
{
    static unsigned int cache[256] = {};
    if (!cache[level]) {
        unsigned char px[3] = { level, level, level };
        glGenTextures(1, &cache[level]);
        glBindTexture(GL_TEXTURE_2D, cache[level]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    return cache[level];
}

class Mesh {
public:
    std::vector<Vertex>       vertices;
    std::vector<unsigned int> indices;
    std::vector<Texture>      textures;
    std::string name;
    glm::vec3   color;
    unsigned int VAO;

    Mesh(std::vector<Vertex> vertices, std::vector<unsigned int> indices, std::vector<Texture> textures,
         std::string name = "", glm::vec3 color = glm::vec3(1.0f))
        : vertices(std::move(vertices)), indices(std::move(indices)), textures(std::move(textures)),
          name(std::move(name)), color(color)
    {
        setupMesh();
    }

    void Draw(Shader& shader)
    {
        unsigned int diffuseNr = 1;
        unsigned int specularNr = 1;
        unsigned int unit = 0;

        for (; unit < textures.size(); unit++)
        {
            glActiveTexture(GL_TEXTURE0 + unit);

            std::string number;
            std::string type = textures[unit].type;
            if (type == "texture_diffuse")
                number = std::to_string(diffuseNr++);
            else if (type == "texture_specular")
                number = std::to_string(specularNr++);

            shader.setInt(("material." + type + number), unit);
            glBindTexture(GL_TEXTURE_2D, textures[unit].id);
        }
        if (diffuseNr == 1) bindFallback(shader, "material.texture_diffuse1", SolidTexture(255), unit++);
        if (specularNr == 1) bindFallback(shader, "material.texture_specular1", SolidTexture(50), unit++);
        shader.setVec3("material.color", color);
        glActiveTexture(GL_TEXTURE0);

        glBindVertexArray(VAO);
        glDrawElements(GL_TRIANGLES, (unsigned int)indices.size(), GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
    }

private:
    unsigned int VBO, EBO;

    static void bindFallback(Shader& shader, const std::string& sampler, unsigned int tex, unsigned int unit)
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, tex);
        shader.setInt(sampler, unit);
    }

    void setupMesh()
    {
        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &VBO);
        glGenBuffers(1, &EBO);

        glBindVertexArray(VAO);

        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Position));

        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));

        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));

        glBindVertexArray(0);
    }
};
#endif