#pragma once

#include <array>
#include <vector>

#include <glad/glad.h>

#include "../data_classes/data_graph.hpp"

namespace engine {

    /**
     * @brief A picture of triangles with depth (a 3D graph, graph/scene_mesh.hpp), drawn by the graphics card into its
     * own texture: with a depth buffer, so what is nearer covers what is behind pixel by pixel, and with 4 samples per
     * pixel for smooth edges. The texture is then shown like an image (ImGui::Image, upside down: v from 1 to 0).
     * Create and use it only while the window's OpenGL context exists.
     */
    class Scene_canvas {
    public:
        Scene_canvas() = default;
        ~Scene_canvas();
        Scene_canvas(const Scene_canvas&) = delete;
        Scene_canvas& operator=(const Scene_canvas&) = delete;

        // Draws "fill" (pushed back a little) and then "lines" (in front of the fill at the same depth) on "background"
        // (red, green, blue, alpha from 0 to 1). "width" and "height": the size of the picture in the units of the
        // vertices; "scale": pixels per unit (bigger on a screen with high DPI). Returns the texture.
        // Leaves the window's framebuffer bound; ImGui sets the rest of what it needs when it draws.
        GLuint Render(const std::vector<dGraph::Mesh_vertex>& fill, const std::vector<dGraph::Mesh_vertex>& lines, float width,
                      float height, float scale, const std::array<float, 4>& background);

    private:
        GLuint program = 0;
        GLuint vertex_array = 0;
        GLuint vertex_buffer = 0;
        GLuint sample_framebuffer = 0; // 4 samples per pixel, with depth
        GLuint sample_color = 0;
        GLuint sample_depth = 0;
        GLuint framebuffer = 0;        // The texture, one sample per pixel
        GLuint texture = 0;
        int pixel_width = 0;
        int pixel_height = 0;
        GLint size_uniform = -1;

        void Create_program();
        void Resize(int new_width, int new_height);
        void Free_targets();
    };
}
