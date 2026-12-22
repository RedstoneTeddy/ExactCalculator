#include "worker.hpp"

#include <algorithm>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <new>
#include <stdexcept>

#include "../utilities/log_handler.hpp"
#include "language_error.hpp"
#include "session.hpp"

namespace lang {

    // Everything the thread uses. Shared, so it stays alive when the Worker stops waiting for it.
    struct Worker::Job {
        std::string input;
        std::shared_ptr<const Variables> variables;
        std::mt19937_64 random;
        dSettings::Effective_settings settings;
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        std::atomic<bool> cancel = false;

        mutable std::mutex mutex;
        mutable std::condition_variable done_signal;
        bool done = false; // Protected by the mutex, like the result
        Job_result result;

        bool Is_done() const {
            const std::lock_guard lock(this->mutex);
            return this->done;
        }
    };
}

// "Library-private" functions
namespace {
    using Job_pointer = std::shared_ptr<lang::Worker::Job>;

    void Run_job(const Job_pointer& job) {
        lang::Job_result result;
        result.input = job->input;
        result.settings = job->settings;
        try {
            const auto calculation_start = std::chrono::steady_clock::now();
            result.evaluation = lang::Calculate_line(job->input, *job->variables, job->settings.precision, job->random, &job->cancel);
            result.calculation_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - calculation_start).count();
            if (!result.evaluation->defined) {
                const lang::Value& value = result.evaluation->value;
                result.result_text = lang::Result_to_text(value, job->settings.output, job->settings.precision);
                dNumber::Output_settings all = job->settings.output; // "Show all digits": D at least N
                all.output_digits = std::clamp(std::max(all.output_digits, job->settings.significant_digits), 1, dNumber::MAX_OUTPUT_DIGITS);
                if (all.output_digits != job->settings.output.output_digits) {
                    result.full_text = lang::Result_to_text(value, all, job->settings.precision);
                    if (result.full_text == result.result_text) {
                        result.full_text.clear();
                    }
                }
                result.copy_text = lang::Value_to_input_text(value, job->settings.precision, lang::MAX_COPY_TEXT_BYTES).value_or("");
            }
        } catch (const lang::Language_error& e) {
            result.evaluation.reset();
            result.error = e.what();
            result.error_span = e.Get_span();
            result.error_detail = e.Get_detail();
        } catch (const std::bad_alloc&) {
            result.evaluation.reset();
            result.error = "Not enough memory for this calculation";
        } catch (const std::exception& e) {
            result.evaluation.reset();
            result.error = e.what(); // Also "Cancelled"
        }
        result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - job->start).count();

        const std::lock_guard lock(job->mutex);
        job->result = std::move(result);
        job->done = true;
        job->done_signal.notify_all();
    }
}

namespace lang {

    Worker::~Worker() {
        this->Cancel();
        // Cancelled threads stop at their next step. Wait a little; one that is stuck in a huge multiplication is
        // left alone, the program is closing anyway.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        for (auto& [job, thread] : this->cancelled) {
            std::unique_lock lock(job->mutex);
            if (job->done_signal.wait_until(lock, deadline, [&] { return job->done; })) {
                lock.unlock();
                thread.join();
            } else {
                lock.unlock();
                util::Log_warning("language/worker.cpp", "A cancelled calculation did not stop in time: " + job->input);
                thread.detach();
            }
        }
    }

    void Worker::Start(std::string input, std::shared_ptr<const Variables> variables, const std::mt19937_64& random,
                       const dSettings::Effective_settings& settings) {
        if (this->job != nullptr) {
            throw std::runtime_error("A calculation is still running");
        }
        this->Join_finished_cancelled();
        auto new_job = std::make_shared<Job>();
        new_job->input = std::move(input);
        new_job->variables = std::move(variables);
        new_job->random = random;
        new_job->settings = settings;
        this->job = new_job;
        this->thread = std::thread([new_job] { Run_job(new_job); });
    }

    double Worker::Get_running_seconds() const {
        if (this->job == nullptr) {
            return 0;
        }
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - this->job->start).count();
    }

    void Worker::Cancel() {
        if (this->job == nullptr) {
            return;
        }
        this->job->cancel = true;
        this->cancelled.emplace_back(std::move(this->job), std::move(this->thread));
        this->job = nullptr;
        this->Join_finished_cancelled();
    }

    std::optional<Job_result> Worker::Take_result() {
        this->Join_finished_cancelled();
        if (this->job == nullptr || !this->job->Is_done()) {
            return std::nullopt;
        }
        this->thread.join(); // Done, so this does not wait
        Job_result result;
        {
            const std::lock_guard lock(this->job->mutex);
            result = std::move(this->job->result);
        }
        this->job = nullptr;
        return result;
    }

    bool Worker::Wait(std::chrono::milliseconds timeout) const {
        if (this->job == nullptr) {
            return true;
        }
        std::unique_lock lock(this->job->mutex);
        return this->job->done_signal.wait_for(lock, timeout, [&] { return this->job->done; });
    }

    void Worker::Join_finished_cancelled() {
        std::erase_if(this->cancelled, [](std::pair<std::shared_ptr<Job>, std::thread>& entry) {
            if (!entry.first->Is_done()) {
                return false;
            }
            entry.second.join();
            return true;
        });
    }
}
