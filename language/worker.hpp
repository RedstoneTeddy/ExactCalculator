#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../data_classes/data_language.hpp"
#include "../data_classes/data_settings.hpp"
#include "evaluator.hpp"

namespace lang {

    // "Copy all digits" of a result longer than this is not offered (a list of a million numbers)
    constexpr std::size_t MAX_COPY_TEXT_BYTES = 1000000;

    struct Job_result {
        std::string input;
        dSettings::Effective_settings settings;      // The settings it was calculated with
        std::optional<Evaluation> evaluation;        // On success
        std::string result_text;                     // "= 7", made in the worker too, because it can be slow (empty for a definition)
        std::string full_text;                       // With all N digits, or empty when that is the result text (dConsole::Line)
        std::string copy_text;                       // The value as it can be typed in again (dConsole::Line)
        std::string error;                           // On failure
        std::optional<dLanguage::Span> error_span;   // When the error has a place in the input
        std::string error_detail;                    // More lines under it, like the user function with the error
        double seconds = 0;                          // From the start until the result was ready, with waiting and text
        double calculation_seconds = 0;              // Only the calculation (the time behind a result)
    };

    // Calculates one line at a time in its own thread, so the window stays responsive.
    //
    // Cancel: the console is free again at once. The thread notices the cancel at the next step of the
    // calculation and ends; one big number operation can not be stopped in the middle, so then the thread
    // finishes it first. Its result is thrown away. The thread only uses its own copy of the variables
    // (a shared snapshot that never changes), so the session can go on in the meantime.
    class Worker {
    public:
        Worker() = default;
        ~Worker(); // Cancels everything and waits a short time for the threads
        Worker(const Worker&) = delete;
        Worker& operator=(const Worker&) = delete;

        // Throws if a calculation is still running
        void Start(std::string input, std::shared_ptr<const Variables> variables, const std::mt19937_64& random,
                   const dSettings::Effective_settings& settings);
        bool Is_busy() const { return this->job != nullptr; }
        double Get_running_seconds() const;
        void Cancel();

        // The result, once the calculation is done. Nothing while it runs or when nothing was started.
        std::optional<Job_result> Take_result();
        // Waits until the calculation is done, at most "timeout". For tests; the window never waits.
        bool Wait(std::chrono::milliseconds timeout) const;

        std::size_t Get_cancelled_count() const { return this->cancelled.size(); } // Threads that still run after Cancel

        struct Job; // What one thread works with. Only worker.cpp knows what is inside.

    private:
        std::shared_ptr<Job> job;
        std::thread thread;
        std::vector<std::pair<std::shared_ptr<Job>, std::thread>> cancelled;

        void Join_finished_cancelled();
    };
}
