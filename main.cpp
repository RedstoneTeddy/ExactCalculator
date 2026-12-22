#include <exception>

#include "engine/window.hpp"
#include "ui/colors.hpp"
#include "ui/user_interface.hpp"
#include "utilities/file_handler.hpp"
#include "utilities/log_handler.hpp"

// "Library-private" functions
namespace {
    // After input, a few frames are drawn, because ImGui sometimes needs a second frame for its layout.
    // Then the window waits for the next input, so an idle calculator uses no processor time.
    constexpr int FRAMES_AFTER_INPUT = 3;
    constexpr double IDLE_WAIT_SECONDS = 0.5; // The blinking cursor still blinks
}

int main() {
    try {
        util::Open_log(util::Get_program_folder() / "log.txt");
        util::Log_info("main.cpp", "Program started");

        engine::Window window("ExactCalculator");
        {
            ui::User_interface user_interface(window);
            int frames_left = FRAMES_AFTER_INPUT;
            while (!window.Should_close()) {
                if (frames_left > 0 || user_interface.Is_calculating()) {
                    glfwPollEvents();
                    frames_left--;
                } else {
                    glfwWaitEventsTimeout(IDLE_WAIT_SECONDS);
                    frames_left = FRAMES_AFTER_INPUT;
                }
                if (window.Is_minimized()) {
                    continue;
                }

                int width = 0;
                int height = 0;
                glfwGetFramebufferSize(window.Get_window(), &width, &height);
                glViewport(0, 0, width, height);
                const ImVec4& background = ui::Colors().background;
                glClearColor(background.x, background.y, background.z, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
                user_interface.Draw_frame();
                window.Show_frame();
            }
        } // The user interface (and its worker threads) ends before the window
        util::Log_info("main.cpp", "Program closed");
    } catch (const std::exception& e) {
        util::Log_error("main.cpp", e.what());
        return 1;
    }
    return 0;
}
