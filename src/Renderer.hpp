#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include <cgltf/cgltf.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <SFML/Graphics/Image.hpp>
#include <glbinding/gl/gl.h>

namespace space {

using namespace gl;
using glm::vec2;
using glm::vec3;
using glm::vec4;
using glm::mat4;

inline std::string readText(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in)
        throw std::runtime_error("Fichier introuvable : " + file.string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct Program {
    GLuint id = 0;

    void load(const std::filesystem::path& vertexPath, const std::filesystem::path& fragmentPath) {
        std::array<GLuint, 2> shaders{};
        std::array<std::filesystem::path, 2> paths{vertexPath, fragmentPath};

        try {
            for (int i = 0; i < 2; ++i) {
                std::string code = readText(paths[i]);
                const char* source = code.c_str();
                GLenum type = (i == 0) ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER;

                shaders[i] = glCreateShader(type);
                glShaderSource(shaders[i], 1, &source, nullptr);
                glCompileShader(shaders[i]);

                GLint success = 0;
                glGetShaderiv(shaders[i], GL_COMPILE_STATUS, &success);
                if (!success) {
                    GLint length = 0;
                    glGetShaderiv(shaders[i], GL_INFO_LOG_LENGTH, &length);
                    std::string log(std::max(length, 1), '\0');
                    glGetShaderInfoLog(shaders[i], length, nullptr, log.data());
                    throw std::runtime_error(paths[i].string() + " : " + log);
                }
            }

            id = glCreateProgram();
            for (auto shader : shaders)
                glAttachShader(id, shader);
            glLinkProgram(id);

            GLint success = 0;
            glGetProgramiv(id, GL_LINK_STATUS, &success);
            if (!success) {
                GLint length = 0;
                glGetProgramiv(id, GL_INFO_LOG_LENGTH, &length);
                std::string log(std::max(length, 1), '\0');
                glGetProgramInfoLog(id, length, nullptr, log.data());
                throw std::runtime_error("Edition de liens GLSL : " + log);
            }
        } catch (...) {
            for (auto shader : shaders)
                if (shader) glDeleteShader(shader);
            if (id) glDeleteProgram(id);
            id = 0;
            throw;
        }

        for (auto shader : shaders)
            glDeleteShader(shader);
    }

    void use() const { glUseProgram(id); }
    GLint location(const char* name) const { return glGetUniformLocation(id, name); }

    void set(const char* name, int value) const { glUniform1i(location(name), value); }
    void set(const char* name, float value) const { glUniform1f(location(name), value); }
    void set(const char* name, vec2 value) const { glUniform2fv(location(name), 1, glm::value_ptr(value)); }
    void set(const char* name, vec3 value) const { glUniform3fv(location(name), 1, glm::value_ptr(value)); }
    void set(const char* name, vec4 value) const { glUniform4fv(location(name), 1, glm::value_ptr(value)); }
    void set(const char* name, const mat4& value) const { glUniformMatrix4fv(location(name), 1, GL_FALSE, glm::value_ptr(value)); }

    void destroy() {
        if (id) glDeleteProgram(id);
        id = 0;
    }
};

struct Vertex {
    vec3 position;
    vec3 normal;
    vec2 uv;
};

struct Mesh {
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ebo = 0;
    GLsizei count = 0;

    void upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        count = static_cast<GLsizei>(indices.size());

        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);

        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);

        glGenBuffers(1, &ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint32_t), indices.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));

        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));

        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));

        glBindVertexArray(0);
    }

    void draw() const {
        glBindVertexArray(vao);
        glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr);
    }

    void destroy() {
        glDeleteBuffers(1, &ebo);
        glDeleteBuffers(1, &vbo);
        glDeleteVertexArrays(1, &vao);
        ebo = 0;
        vbo = 0;
        vao = 0;
    }
};

inline void makeLaserBolt(Mesh& mesh) {
    constexpr int seg = 10;
    constexpr float radius = 0.04f;
    constexpr float halfLen = 0.85f;

    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;

    vertices.push_back({{0.f, 0.f, -halfLen * 1.15f}, {0.f, 0.f, -1.f}, {0.5f, 0.f}});
    for (int ring = 0; ring < 2; ++ring) {
        float z = (ring == 0) ? -halfLen : halfLen;
        for (int i = 0; i <= seg; ++i) {
            float angle = float(i) / seg * 6.2831853f;
            vec3 normal(std::cos(angle), std::sin(angle), 0.f);
            vertices.push_back({vec3(normal.x * radius, normal.y * radius, z), normal, {float(i) / seg, float(ring)}});
        }
    }
    vertices.push_back({{0.f, 0.f, halfLen * 1.15f}, {0.f, 0.f, 1.f}, {0.5f, 1.f}});

    uint32_t ring0 = 1;
    uint32_t ring1 = 1 + seg + 1;
    uint32_t tip = ring1 + seg + 1;

    for (int i = 0; i < seg; ++i) {
        indices.insert(indices.end(), {0, ring0 + i + 1, ring0 + i});
        indices.insert(indices.end(), {ring0 + i, ring0 + i + 1, ring1 + i});
        indices.insert(indices.end(), {ring0 + i + 1, ring1 + i + 1, ring1 + i});
        indices.insert(indices.end(), {ring1 + i, ring1 + i + 1, tip});
    }

    mesh.upload(vertices, indices);
}

inline GLuint loadTexture(const std::filesystem::path& file, bool srgb = false, bool flipY = true) {
    sf::Image image;
    if (!image.loadFromFile(file))
        throw std::runtime_error("Texture illisible : " + file.string());
    if (flipY)
        image.flipVertically();

    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);

    auto size = image.getSize();
    glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8,
                 size.x, size.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.getPixelsPtr());
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return id;
}

inline void bindTexture(GLuint id, int unit) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, id);
}

inline GLuint makeTexture(int width, int height, bool depth) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);

    glTexImage2D(GL_TEXTURE_2D, 0, depth ? GL_DEPTH_COMPONENT24 : GL_RGBA16F,
                 width, height, 0, depth ? GL_DEPTH_COMPONENT : GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, depth ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, depth ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return id;
}

inline void checkFramebuffer() {
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Framebuffer OpenGL incomplet.");
}

struct RenderTargets {
    GLuint fbo = 0;
    GLuint color = 0;
    GLuint depth = 0;
    std::array<GLuint, 2> blurFbo{};
    std::array<GLuint, 2> blur{};
    int width = 0;
    int height = 0;

    void destroy() {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &color);
        glDeleteTextures(1, &depth);
        glDeleteFramebuffers(2, blurFbo.data());
        glDeleteTextures(2, blur.data());

        fbo = color = depth = 0;
        blurFbo = {};
        blur = {};
    }

    void resize(int w, int h) {
        if (w == width && h == height)
            return;

        destroy();
        width = w;
        height = h;

        color = makeTexture(w, h, false);
        depth = makeTexture(w, h, true);

        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
        checkFramebuffer();

        int halfW = std::max(w / 2, 1);
        int halfH = std::max(h / 2, 1);
        glGenFramebuffers(2, blurFbo.data());
        for (int i = 0; i < 2; ++i) {
            blur[i] = makeTexture(halfW, halfH, false);
            glBindFramebuffer(GL_FRAMEBUFFER, blurFbo[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, blur[i], 0);
            checkFramebuffer();
        }

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
};

struct PbrMaterial {
    vec4 baseColor{1.f};
    vec3 emissive{0.f};
    float metallic = 1.f;
    float roughness = 1.f;
    float emissiveStrength = 1.f;
    GLuint baseMap = 0;
    GLuint mrMap = 0;
    GLuint normalMap = 0;
    GLuint emissiveMap = 0;
};

struct GltfPart {
    Mesh mesh;
    int material = 0;
};

struct GltfModel {
    std::vector<GltfPart> parts;
    std::vector<PbrMaterial> materials;
    std::vector<GLuint> textures;

    void destroy() {
        for (auto& part : parts)
            part.mesh.destroy();
        if (!textures.empty())
            glDeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
        parts.clear();
        materials.clear();
        textures.clear();
    }
};

// Charge les modèles glTF et leurs textures associées
inline void loadGltf(GltfModel& model, const std::filesystem::path& gltfPath, const std::filesystem::path& assetRoot = {}) {
    cgltf_options options{};
    cgltf_data* raw = nullptr;
    std::string pathStr = gltfPath.string();

    if (cgltf_parse_file(&options, pathStr.c_str(), &raw) != cgltf_result_success)
        throw std::runtime_error("Impossible de lire le fichier glTF : " + pathStr);

    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
    if (cgltf_load_buffers(&options, data.get(), pathStr.c_str()) != cgltf_result_success)
        throw std::runtime_error("Impossible de charger le fichier .bin glTF : " + pathStr);

    auto modelDir = gltfPath.parent_path();
    std::unordered_map<const cgltf_image*, GLuint> textureCache;

    auto resolveTexture = [&](const cgltf_texture_view& view, bool srgb) -> GLuint {
        if (!view.texture || !view.texture->image || !view.texture->image->uri)
            return 0;

        const cgltf_image* img = view.texture->image;
        if (auto it = textureCache.find(img); it != textureCache.end())
            return it->second;

        std::filesystem::path uri(img->uri);
        std::filesystem::path file = modelDir / uri;
        if (!std::filesystem::exists(file) && !assetRoot.empty()) {
            if (std::filesystem::exists(assetRoot / uri))
                file = assetRoot / uri;
            else
                file = assetRoot / "textures" / uri.filename();
        }

        GLuint id = loadTexture(file, srgb, false);
        textureCache[img] = id;
        model.textures.push_back(id);
        return id;
    };

    std::unordered_map<const cgltf_material*, int> materialIndex;
    for (cgltf_size i = 0; i < data->materials_count; ++i) {
        const auto& src = data->materials[i];
        PbrMaterial mat;

        if (src.has_pbr_metallic_roughness) {
            const auto& pbr = src.pbr_metallic_roughness;
            mat.baseColor = glm::make_vec4(pbr.base_color_factor);
            mat.metallic = pbr.metallic_factor;
            mat.roughness = pbr.roughness_factor;
            mat.baseMap = resolveTexture(pbr.base_color_texture, true);
            mat.mrMap = resolveTexture(pbr.metallic_roughness_texture, false);
        }

        mat.emissive = glm::make_vec3(src.emissive_factor);
        if (src.has_emissive_strength)
            mat.emissiveStrength = src.emissive_strength.emissive_strength;
        mat.normalMap = resolveTexture(src.normal_texture, false);
        mat.emissiveMap = resolveTexture(src.emissive_texture, true);

        materialIndex[&src] = static_cast<int>(model.materials.size());
        model.materials.push_back(mat);
    }
    if (model.materials.empty())
        model.materials.emplace_back();

    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node* node = &data->nodes[ni];
        if (!node->mesh)
            continue;

        cgltf_float matData[16];
        cgltf_node_transform_world(node, matData);
        mat4 xform = glm::make_mat4(matData);
        glm::mat3 normMat = glm::transpose(glm::inverse(glm::mat3(xform)));

        for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
            const auto& prim = node->mesh->primitives[pi];
            const cgltf_accessor* pos = cgltf_find_accessor(&prim, cgltf_attribute_type_position, 0);
            const cgltf_accessor* norm = cgltf_find_accessor(&prim, cgltf_attribute_type_normal, 0);
            const cgltf_accessor* uv = cgltf_find_accessor(&prim, cgltf_attribute_type_texcoord, 0);
            if (!pos || !prim.indices)
                continue;

            std::vector<Vertex> vertices(pos->count);
            for (cgltf_size v = 0; v < pos->count; ++v) {
                vec3 p{};
                vec3 n(0.f, 1.f, 0.f);
                vec2 t{};

                cgltf_accessor_read_float(pos, v, &p.x, 3);
                if (norm)
                    cgltf_accessor_read_float(norm, v, &n.x, 3);
                if (uv)
                    cgltf_accessor_read_float(uv, v, &t.x, 2);

                vertices[v] = {vec3(xform * vec4(p, 1.f)), glm::normalize(normMat * n), t};
            }

            std::vector<uint32_t> indices(prim.indices->count);
            for (cgltf_size k = 0; k < prim.indices->count; ++k)
                indices[k] = static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, k));

            GltfPart part;
            part.material = (prim.material && materialIndex.contains(prim.material)) ? materialIndex[prim.material] : 0;
            part.mesh.upload(vertices, indices);
            model.parts.push_back(std::move(part));
        }
    }
}

}
