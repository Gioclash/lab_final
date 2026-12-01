#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <SFML/Graphics/Image.hpp>
#include <glbinding/gl/gl.h>

namespace forest {
using namespace gl;
using glm::vec2;
using glm::vec3;
using glm::vec4;
using glm::mat4;

inline std::string readText(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("Fichier introuvable : " + file.string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct Program {
    GLuint id = 0;
    void load(const std::filesystem::path& vertex, const std::filesystem::path& fragment) {
        std::array<GLuint, 2> shaders{};
        std::array<std::filesystem::path, 2> paths{vertex, fragment};
        try {
            for (int i = 0; i < 2; ++i) {
                std::string code = readText(paths[i]);
                const char* source = code.c_str();
                shaders[i] = glCreateShader(i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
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
            for (auto shader : shaders) glAttachShader(id, shader);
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
            for (auto shader : shaders) if (shader) glDeleteShader(shader);
            if (id) glDeleteProgram(id);
            id = 0;
            throw;
        }
        for (auto shader : shaders) glDeleteShader(shader);
    }
    void use() const { glUseProgram(id); }
    GLint location(const char* name) const { return glGetUniformLocation(id, name); }
    void set(const char* name, int value) const { glUniform1i(location(name), value); }
    void set(const char* name, float value) const { glUniform1f(location(name), value); }
    void set(const char* name, vec2 value) const { glUniform2fv(location(name), 1, glm::value_ptr(value)); }
    void set(const char* name, vec3 value) const { glUniform3fv(location(name), 1, glm::value_ptr(value)); }
    void set(const char* name, const mat4& value) const { glUniformMatrix4fv(location(name), 1, GL_FALSE, glm::value_ptr(value)); }
    void destroy() { if (id) glDeleteProgram(id); id = 0; }
};

struct Vertex { vec3 position, normal; vec2 uv; };
struct Mesh {
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei count = 0;
    void upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        count = static_cast<GLsizei>(indices.size());
        glGenVertexArrays(1, &vao); glBindVertexArray(vao);
        glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &ebo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint32_t), indices.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
        glBindVertexArray(0);
    }
    void draw() const { glBindVertexArray(vao); glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr); }
    void destroy() {
        glDeleteBuffers(1, &ebo); glDeleteBuffers(1, &vbo); glDeleteVertexArrays(1, &vao);
        ebo = vbo = vao = 0;
    }
};

// Lecteur du format exact du modele fourni, avec refus explicite des autres dispositions.
inline void loadMushroom(Mesh& mesh, const std::filesystem::path& path) {
    if constexpr (std::endian::native != std::endian::little)
        throw std::runtime_error("Le lecteur PLY necessite une machine little-endian.");
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Modele introuvable : " + path.string());
    std::string line;
    std::getline(in, line);
    if (line != "ply") throw std::runtime_error("Signature PLY invalide.");
    size_t vertexCount = 0, faceCount = 0;
    bool binary = false, ended = false;
    std::vector<std::string> properties;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "format binary_little_endian 1.0") binary = true;
        if (line.starts_with("element vertex ")) vertexCount = std::stoul(line.substr(15));
        if (line.starts_with("element face ")) faceCount = std::stoul(line.substr(13));
        if (line.starts_with("property ")) properties.push_back(line);
        if (line == "end_header") { ended = true; break; }
    }
    const std::vector<std::string> expected{
        "property float x", "property float y", "property float z",
        "property float nx", "property float ny", "property float nz",
        "property float s", "property float t", "property list uchar uint vertex_indices"};
    if (!binary || !ended || properties != expected || !vertexCount || vertexCount > 10000000 || faceCount > 10000000)
        throw std::runtime_error("Disposition PLY non prise en charge.");
    std::vector<Vertex> vertices(vertexCount);
    vec3 low(std::numeric_limits<float>::max()), high(-std::numeric_limits<float>::max());
    for (auto& v : vertices) {
        std::array<float, 8> values{};
        in.read(reinterpret_cast<char*>(values.data()), sizeof(values));
        for (float x : values) if (!std::isfinite(x)) throw std::runtime_error("Sommet PLY non fini.");
        v = {{values[0], values[1], values[2]}, {values[3], values[4], values[5]}, {values[6], values[7]}};
        low = glm::min(low, v.position); high = glm::max(high, v.position);
    }
    // Pied a y=0 et hauteur de six unites, independamment des unites Blender.
    float height = high.y - low.y;
    if (height <= 0) throw std::runtime_error("Modele PLY de hauteur nulle.");
    vec3 center((low.x + high.x) * .5f, low.y, (low.z + high.z) * .5f);
    for (auto& v : vertices) v.position = (v.position - center) * (6.f / height);
    std::vector<uint32_t> indices;
    indices.reserve(faceCount * 3);
    for (size_t face = 0; face < faceCount; ++face) {
        uint8_t n = 0;
        in.read(reinterpret_cast<char*>(&n), 1);
        if (n < 3) throw std::runtime_error("Face PLY invalide.");
        std::vector<uint32_t> polygon(n);
        in.read(reinterpret_cast<char*>(polygon.data()), n * sizeof(uint32_t));
        for (auto i : polygon) if (i >= vertexCount) throw std::runtime_error("Indice PLY hors limites.");
        for (size_t j = 1; j + 1 < n; ++j) indices.insert(indices.end(), {polygon[0], polygon[j], polygon[j+1]});
    }
    if (!in) throw std::runtime_error("Modele PLY tronque.");
    mesh.upload(vertices, indices);
}

inline float groundHeight(float x, float z) {
    float r = std::sqrt(x*x+z*z);
    return -.22f + .13f*std::sin(x*.7f)*std::cos(z*.6f) - .018f*r;
}
inline void makeGround(Mesh& mesh) {
    constexpr int n = 160;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    for (int z = 0; z <= n; ++z) for (int x = 0; x <= n; ++x) {
        float px = (float(x)/n-.5f)*70, pz = (float(z)/n-.5f)*70;
        const float e = .05f;
        vec3 normal = glm::normalize(vec3(groundHeight(px-e,pz)-groundHeight(px+e,pz),2*e,
            groundHeight(px,pz-e)-groundHeight(px,pz+e)));
        vertices.push_back({{px,groundHeight(px,pz),pz},normal,{px*.1f,pz*.1f}});
    }
    for (int z = 0; z < n; ++z) for (int x = 0; x < n; ++x) {
        uint32_t a = z*(n+1)+x, b = a+n+1;
        indices.insert(indices.end(), {a,b,a+1,a+1,b,b+1});
    }
    mesh.upload(vertices, indices);
}

inline GLuint loadTexture(const std::filesystem::path& file, bool srgb = false) {
    sf::Image image;
    if (!image.loadFromFile(file)) throw std::runtime_error("Texture illisible : " + file.string());
    image.flipVertically();
    GLuint id;
    glGenTextures(1, &id); glBindTexture(GL_TEXTURE_2D, id);
    auto size = image.getSize();
    glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, size.x, size.y, 0,
        GL_RGBA, GL_UNSIGNED_BYTE, image.getPixelsPtr());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return id;
}
inline void bindTexture(GLuint id, int unit) {
    glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, id);
}
inline GLuint makeTexture(int width, int height, bool depth) {
    GLuint id;
    glGenTextures(1, &id); glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, depth ? GL_DEPTH_COMPONENT24 : GL_RGBA16F, width, height, 0,
        depth ? GL_DEPTH_COMPONENT : GL_RGBA, GL_FLOAT, nullptr);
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
    GLuint fbo = 0, color = 0, depth = 0;
    std::array<GLuint, 2> blurFbo{}, blur{};
    int width = 0, height = 0;
    void destroy() {
        glDeleteFramebuffers(1, &fbo); glDeleteTextures(1, &color); glDeleteTextures(1, &depth);
        glDeleteFramebuffers(2, blurFbo.data()); glDeleteTextures(2, blur.data());
        fbo = color = depth = 0; blurFbo = {}; blur = {};
    }
    void resize(int w, int h) {
        if (w == width && h == height) return;
        destroy(); width = w; height = h;
        color = makeTexture(w,h,false); depth = makeTexture(w,h,true);
        glGenFramebuffers(1,&fbo); glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);
        checkFramebuffer();
        glGenFramebuffers(2,blurFbo.data());
        for (int i=0;i<2;++i) {
            blur[i]=makeTexture(std::max(w/2,1),std::max(h/2,1),false);
            glBindFramebuffer(GL_FRAMEBUFFER,blurFbo[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,blur[i],0);
            checkFramebuffer();
        }
        glBindFramebuffer(GL_FRAMEBUFFER,0);
    }
};
} // namespace forest
