#include "scene_canvas.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>

// "Library-private" functions
namespace {
    constexpr int SAMPLES = 4;

    const char* const VERTEX_SHADER = R"(#version 430 core
layout(location = 0) in vec2 position;
layout(location = 1) in float depth;
layout(location = 2) in vec4 color;
uniform vec2 size;
out vec4 vertex_color;
void main() {
    // Pixels from the top left. Depths of the scene are within about -2 to 2 (bigger is nearer); z of OpenGL within -1
    // and 1, smaller is nearer.
    gl_Position = vec4(position.x / size.x * 2.0 - 1.0, 1.0 - position.y / size.y * 2.0, clamp(-depth * 0.45, -0.999, 0.999), 1.0);
    vertex_color = color;
}
)";

    const char* const FRAGMENT_SHADER = R"(#version 430 core
in vec4 vertex_color;
out vec4 frame_color;
void main() {
    frame_color = vertex_color;
}
)";

    GLuint Compile(GLenum kind, const char* source) {
        const GLuint shader = glCreateShader(kind);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            std::string log(1024, '\0');
            glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
            glDeleteShader(shader);
            throw std::runtime_error("A shader of the 3D graph does not compile: " + log);
        }
        return shader;
    }
}

namespace engine {

    Scene_canvas::~Scene_canvas() {
        this->Free_targets();
        if (this->vertex_buffer != 0) {
            glDeleteBuffers(1, &this->vertex_buffer);
        }
        if (this->vertex_array != 0) {
            glDeleteVertexArrays(1, &this->vertex_array);
        }
        if (this->program != 0) {
            glDeleteProgram(this->program);
        }
    }

    void Scene_canvas::Create_program() {
        const GLuint vertex = Compile(GL_VERTEX_SHADER, VERTEX_SHADER);
        const GLuint fragment = Compile(GL_FRAGMENT_SHADER, FRAGMENT_SHADER);
        this->program = glCreateProgram();
        glAttachShader(this->program, vertex);
        glAttachShader(this->program, fragment);
        glLinkProgram(this->program);
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        GLint ok = 0;
        glGetProgramiv(this->program, GL_LINK_STATUS, &ok);
        if (!ok) {
            throw std::runtime_error("The shaders of the 3D graph do not link");
        }
        this->size_uniform = glGetUniformLocation(this->program, "size");

        glGenVertexArrays(1, &this->vertex_array);
        glGenBuffers(1, &this->vertex_buffer);
        glBindVertexArray(this->vertex_array);
        glBindBuffer(GL_ARRAY_BUFFER, this->vertex_buffer);
        constexpr GLsizei STRIDE = sizeof(dGraph::Mesh_vertex);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, STRIDE, reinterpret_cast<void*>(offsetof(dGraph::Mesh_vertex, x)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, STRIDE, reinterpret_cast<void*>(offsetof(dGraph::Mesh_vertex, depth)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, STRIDE, reinterpret_cast<void*>(offsetof(dGraph::Mesh_vertex, color)));
        glBindVertexArray(0);
    }

    void Scene_canvas::Free_targets() {
        if (this->sample_framebuffer != 0) {
            glDeleteFramebuffers(1, &this->sample_framebuffer);
            glDeleteRenderbuffers(1, &this->sample_color);
            glDeleteRenderbuffers(1, &this->sample_depth);
            glDeleteFramebuffers(1, &this->framebuffer);
            glDeleteTextures(1, &this->texture);
        }
        this->sample_framebuffer = this->sample_color = this->sample_depth = this->framebuffer = this->texture = 0;
        this->pixel_width = this->pixel_height = 0;
    }

    void Scene_canvas::Resize(int new_width, int new_height) {
        this->Free_targets();
        this->pixel_width = new_width;
        this->pixel_height = new_height;

        glGenRenderbuffers(1, &this->sample_color);
        glBindRenderbuffer(GL_RENDERBUFFER, this->sample_color);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_RGBA8, new_width, new_height);
        glGenRenderbuffers(1, &this->sample_depth);
        glBindRenderbuffer(GL_RENDERBUFFER, this->sample_depth);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_DEPTH_COMPONENT24, new_width, new_height);
        glGenFramebuffers(1, &this->sample_framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, this->sample_framebuffer);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, this->sample_color);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, this->sample_depth);

        glGenTextures(1, &this->texture);
        glBindTexture(GL_TEXTURE_2D, this->texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, new_width, new_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &this->framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, this->framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, this->texture, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    GLuint Scene_canvas::Render(const std::vector<dGraph::Mesh_vertex>& fill, const std::vector<dGraph::Mesh_vertex>& lines, float width,
                                float height, float scale, const std::array<float, 4>& background) {
        if (this->program == 0) {
            this->Create_program();
        }
        const int new_width = std::max(1, static_cast<int>(width * scale + 0.5f));
        const int new_height = std::max(1, static_cast<int>(height * scale + 0.5f));
        if (new_width != this->pixel_width || new_height != this->pixel_height) {
            this->Resize(new_width, new_height);
        }

        glBindFramebuffer(GL_FRAMEBUFFER, this->sample_framebuffer);
        glViewport(0, 0, this->pixel_width, this->pixel_height);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_CULL_FACE);
        glClearColor(background[0], background[1], background[2], background[3]);
        glClearDepth(1.0);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_MULTISAMPLE);

        glUseProgram(this->program);
        glUniform2f(this->size_uniform, width, height);
        glBindVertexArray(this->vertex_array);
        glBindBuffer(GL_ARRAY_BUFFER, this->vertex_buffer);
        const auto draw = [&](const std::vector<dGraph::Mesh_vertex>& vertices) {
            if (vertices.empty()) {
                return;
            }
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(dGraph::Mesh_vertex)), vertices.data(),
                         GL_STREAM_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
        };
        // The surfaces a little behind, so the lines on them win at the same depth
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.0f, 1.0f);
        draw(fill);
        glDisable(GL_POLYGON_OFFSET_FILL);
        draw(lines);
        glBindVertexArray(0);
        glUseProgram(0);
        glDisable(GL_DEPTH_TEST);

        // The samples into the texture
        glBindFramebuffer(GL_READ_FRAMEBUFFER, this->sample_framebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, this->framebuffer);
        glBlitFramebuffer(0, 0, this->pixel_width, this->pixel_height, 0, 0, this->pixel_width, this->pixel_height, GL_COLOR_BUFFER_BIT,
                          GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return this->texture;
    }
}
