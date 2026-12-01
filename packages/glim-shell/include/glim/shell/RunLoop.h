#pragma once

#include <chrono>
#include <functional>

namespace glim::shell {

// One run loop per thread. Every shell implements this contract; its
// platform state stays in its own LocalRunLoop.
class RunLoop final {
 public:
  struct TaskContext {
    void cancel() { cancelled_ = true; }
    void stop() { stopped_ = true; }

   private:
    friend class RunLoop;
    bool cancelled_ = false;
    bool stopped_ = false;
  };

  using Task = std::function<void(TaskContext&)>;
  using FrameCallback = std::function<void()>;

  RunLoop();

  void run();
  void wake();
  void stop();
  void scheduleTimer(std::chrono::duration<float>);
  void scheduleTask(Task);
  void scheduleRepeatedTask(Task);
  void scheduleFrameCallback(FrameCallback);
  void requestFrame();

 private:
  struct ScheduledTask {
    void operator()(TaskContext& context) const { task(context); }
    Task task;
    bool repeated = false;
  };

  struct LocalRunLoop;

  LocalRunLoop& local_;
};

}  // namespace glim::shell
