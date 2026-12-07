#ifndef MODEL_H
#define MODEL_H

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

// stb_image.h is a single-header image loader. It must have its
// implementation compiled exactly ONCE in the whole project - this file is
// where that happens via STB_IMAGE_IMPLEMENTATION. If you #include
// <stb_image.h> anywhere else, do NOT define STB_IMAGE_IMPLEMENTATION again,
// or you'll get "LNK2005: already defined" linker errors.
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "mesh.h"
#include "shader.h"

#include <string>
#include <vector>
#include <iostream>
#include <cstring>

unsigned int TextureFromFile(const char* path, const std::string& directory);

// Model: runs Assimp on a file (.obj, .fbx, .gltf, .dae, ...), walks the scene's node tree, and turns every piece of geometry it finds into a Mesh.
class Model {
public:
    std::vector<Texture> textures_loaded; // cache: don't load the same file twice
    std::vector<Mesh>    meshes;
    std::string directory;
    bool loaded = false; // false if Assimp could not read the file; Draw() then draws nothing

    Model(const std::string& path)
    {
        loadModel(path);
    }

    // Opaque meshes first, then see-through ones (e.g. clock glass) so they blend over what is behind them.
    void Draw(Shader& shader)
    {
        for (auto& m : meshes) if (!m.IsTransparent()) m.Draw(shader);
        for (auto& m : meshes) if (m.IsTransparent()) m.Draw(shader);
    }

private:
    void loadModel(const std::string& path)
    {
        Assimp::Importer importer;
        // Triangulate: convert any quads/n-gons to triangles, since that's all
        // our pipeline draws. FlipUVs: most image formats have (0,0) at the
        // top-left, OpenGL expects (0,0) at the bottom-left. GenNormals: makes
        // up normals for models that don't ship any, so lighting doesn't crash.
        const aiScene* scene = importer.ReadFile(path,
            aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_GenNormals);

        if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode)
        {
            std::cerr << "ERROR::ASSIMP:: " << path << ": " << importer.GetErrorString() << std::endl;
            return;
        }
        directory = path.substr(0, path.find_last_of("/\\")); // accept both / and Windows \ separators

        processNode(scene->mRootNode, scene, aiMatrix4x4());
        loaded = true;

        // Load report: lets us vet every downloaded asset (parts, textures) before placing it.
        std::cout << "MODEL " << path << ": " << meshes.size() << " meshes, " << textures_loaded.size() << " textures\n";
        for (size_t i = 0; i < meshes.size() && i < 12; i++)
            std::cout << "  mesh '" << meshes[i].name << "' verts=" << meshes[i].vertices.size()
                      << " textures=" << meshes[i].textures.size() << " alpha=" << meshes[i].color.a << "\n";
        if (meshes.size() > 12) std::cout << "  ... " << meshes.size() - 12 << " more meshes\n";
        for (auto& t : textures_loaded)
            std::cout << "  " << t.type << " " << t.path << (t.id ? "" : "  (FAILED)") << "\n";
    }

    // Assimp stores geometry in a tree of nodes. Each node has a transform
    // relative to its parent, so a part's real place in the model is the
    // product of all transforms from the root down to it. We bake that into
    // the vertices, then flatten the tree into one list of meshes.
    void processNode(aiNode* node, const aiScene* scene, const aiMatrix4x4& parentTransform)
    {
        aiMatrix4x4 transform = parentTransform * node->mTransformation;
        for (unsigned int i = 0; i < node->mNumMeshes; i++)
        {
            aiMesh* mesh = scene->mMeshes[node->mMeshes[i]];
            meshes.push_back(processMesh(mesh, scene, transform, node->mName.C_Str()));
        }
        for (unsigned int i = 0; i < node->mNumChildren; i++)
            processNode(node->mChildren[i], scene, transform);
    }

    // Converts one aiMesh (Assimp's format) into our own Vertex/index/Texture
    // vectors, which is what our Mesh class (and our VAO layout) expects.
    Mesh processMesh(aiMesh* mesh, const aiScene* scene, const aiMatrix4x4& transform, const std::string& nodeName)
    {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        std::vector<Texture> textures;

        // Normals use the inverse-transpose so non-uniform scales don't tilt them (Lab 5 normal matrix).
        aiMatrix3x3 normalMatrix = aiMatrix3x3(transform).Inverse().Transpose();

        for (unsigned int i = 0; i < mesh->mNumVertices; i++)
        {
            Vertex vertex;
            aiVector3D p = transform * mesh->mVertices[i];
            vertex.Position = glm::vec3(p.x, p.y, p.z);

            if (mesh->HasNormals())
            {
                aiVector3D n = (normalMatrix * mesh->mNormals[i]).Normalize();
                vertex.Normal = glm::vec3(n.x, n.y, n.z);
            }
            else
                vertex.Normal = glm::vec3(0.0f, 1.0f, 0.0f);

            // Assimp supports up to 8 sets of texture coordinates per vertex;
            // we only ever use the first set (mTextureCoords[0]).
            if (mesh->mTextureCoords[0])
                vertex.TexCoords = glm::vec2(mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y);
            else
                vertex.TexCoords = glm::vec2(0.0f, 0.0f);

            vertices.push_back(vertex);
        }

        // Assimp groups indices into "faces" (each a triangle, after
        // aiProcess_Triangulate); flatten them into one plain index list.
        for (unsigned int i = 0; i < mesh->mNumFaces; i++)
        {
            aiFace face = mesh->mFaces[i];
            for (unsigned int j = 0; j < face.mNumIndices; j++)
                indices.push_back(face.mIndices[j]);
        }

        glm::vec4 color(1.0f);
        if (mesh->mMaterialIndex < scene->mNumMaterials)
        {
            aiMaterial* material = scene->mMaterials[mesh->mMaterialIndex];
            auto diffuseMaps = loadMaterialTextures(material, aiTextureType_DIFFUSE, "texture_diffuse");
            textures.insert(textures.end(), diffuseMaps.begin(), diffuseMaps.end());
            auto specularMaps = loadMaterialTextures(material, aiTextureType_SPECULAR, "texture_specular");
            textures.insert(textures.end(), specularMaps.begin(), specularMaps.end());

            // Diffuse colour tints the map; untextured parts (e.g. glTF glass) get their colour from here.
            aiColor4D diffuse;
            if (material->Get(AI_MATKEY_COLOR_DIFFUSE, diffuse) == AI_SUCCESS)
                color = glm::vec4(diffuse.r, diffuse.g, diffuse.b, 1.0f);
            if (!diffuseMaps.empty())
                color = glm::vec4(1.0f); // shortcut: OBJ files often set Kd to grey alongside a map; trust the map
            float opacity = 1.0f;
            if (material->Get(AI_MATKEY_OPACITY, opacity) == AI_SUCCESS)
                color.a = opacity;
        }

        return Mesh(vertices, indices, textures, nodeName, color);
    }

    std::vector<Texture> loadMaterialTextures(aiMaterial* mat, aiTextureType type, const std::string& typeName)
    {
        std::vector<Texture> textures;
        for (unsigned int i = 0; i < mat->GetTextureCount(type); i++)
        {
            aiString str;
            mat->GetTexture(type, i, &str);

            bool alreadyLoaded = false;
            for (unsigned int j = 0; j < textures_loaded.size(); j++)
            {
                if (std::strcmp(textures_loaded[j].path.c_str(), str.C_Str()) == 0)
                {
                    if (textures_loaded[j].id) textures.push_back(textures_loaded[j]);
                    alreadyLoaded = true;
                    break;
                }
            }
            if (!alreadyLoaded)
            {
                Texture texture;
                texture.id = TextureFromFile(str.C_Str(), directory);
                texture.type = typeName;
                texture.path = str.C_Str();
                if (texture.id) textures.push_back(texture); // failed load -> mesh falls back to a solid texture
                textures_loaded.push_back(texture); // remember it for next time (failures too, so no retry spam)
            }
        }
        return textures;
    }
};

// Loads an image file from disk into a new OpenGL texture and returns its ID (0 if the file can't be read).
inline unsigned int TextureFromFile(const char* path, const std::string& directory)
{
    std::string filename = directory + '/' + std::string(path);

    int width, height, nrComponents;
    unsigned char* data = stbi_load(filename.c_str(), &width, &height, &nrComponents, 0);
    unsigned int textureID = 0;
    if (data)
    {
        glGenTextures(1, &textureID);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // rows of odd-width RGB images aren't 4-byte aligned
        GLenum format = GL_RGB;
        if (nrComponents == 1)      format = GL_RED;
        else if (nrComponents == 3) format = GL_RGB;
        else if (nrComponents == 4) format = GL_RGBA;

        glBindTexture(GL_TEXTURE_2D, textureID);
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        stbi_image_free(data);
    }
    else
    {
        std::cerr << "Texture failed to load at path: " << filename << std::endl;
    }

    return textureID;
}
#endif