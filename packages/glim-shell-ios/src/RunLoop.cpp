#include <CoreFoundation/CoreFoundation.h>
#include <glim/shell/RunLoop.h>

#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <atomic>
#include <mutex>
#include <vector>

namespace glim::shell {
namespace {

constexpr CFTimeInterval kDistantFuture = 1.0e10;

}  // namespace

struct RunLoop::LocalRunLoop {
  static LocalRunLoop& get();
  LocalRunLoop() noexcept;
  ~LocalRunLoop();

  // CF timer entry: wakes run(), or drains tasks when run() is not entered.
  static void onTimer(CFRunLoopTimerRef, void*);
  void drain();
  void armOutsideRun();

  CFRunLoopRef runLoop = nullptr;
  CFRunLoopTimerRef timer = nullptr;
  std::atomic_bool running{false};
  std::mutex mutex;
  std::vector<ScheduledTask> tasks;
  FrameCallback frameCallback;
};

RunLoop::LocalRunLoop& RunLoop::LocalRunLoop::get() {
  thread_local LocalRunLoop runLoop;
  return runLoop;
}

RunLoop::LocalRunLoop::LocalRunLoop() noexcept : runLoop(CFRunLoopGetCurrent()) {
  CFRunLoopTimerContext ctx{};
  ctx.version = 0;
  ctx.info = runLoop;
  timer =
    CFRunLoopTimerCreate(kCFAllocatorDefault, kDistantFuture, kDistantFuture, 0, 0, onTimer, &ctx);
  CFRunLoopAddTimer(runLoop, timer, kCFRunLoopCommonModes);
}

RunLoop::LocalRunLoop::~LocalRunLoop() {
  CFRunLoopRemoveTimer(runLoop, timer, kCFRunLoopCommonModes);
  CFRelease(timer);
}

RunLoop::RunLoop() : local_(LocalRunLoop::get()) {}

void RunLoop::run() {
  local_.running = true;
  while (local_.running.load(std::memory_order_relaxed)) {
    const auto result = CFRunLoopRunInMode(kCFRunLoopDefaultMode, kDistantFuture, true);
    if (result == kCFRunLoopRunFinished) {
      break;
    }
    FrameCallback frame;
    {
      std::scoped_lock lock(local_.mutex);
      frame = local_.frameCallback;
    }
    if (frame) {
      frame();
    }
    local_.drain();
  }
}

void RunLoop::LocalRunLoop::onTimer(CFRunLoopTimerRef, void*) {
  LocalRunLoop& local = get();
  if (local.running.load(std::memory_order_relaxed)) {
    CFRunLoopStop(local.runLoop);
  } else {
    local.drain();
  }
}

void RunLoop::LocalRunLoop::drain() {
  std::vector<ScheduledTask> due;
  std::vector<ScheduledTask> repeated;
  {
    std::scoped_lock lock(mutex);
    std::move(tasks.begin(), tasks.end(), std::back_inserter(due));
    tasks.clear();
  }
  for (auto& task : due) {
    TaskContext context;
    task(context);
    if (context.stopped_) {
      running = false;
    }
    if (task.repeated && !context.cancelled_) {
      repeated.push_back(std::move(task));
    }
  }
  std::scoped_lock lock(mutex);
  std::move(repeated.begin(), repeated.end(), std::back_inserter(tasks));
}

void RunLoop::wake() { CFRunLoopStop(local_.runLoop); }

void RunLoop::stop() {
  if (!local_.running.load(std::memory_order_relaxed)) {
    // Under UIApplicationMain there is no loop to return from.
    std::fflush(nullptr);
    std::exit(0);
  }
  local_.running = false;
  CFRunLoopStop(local_.runLoop);
}

void RunLoop::scheduleTimer(std::chrono::duration<float> delay) {
  CFRunLoopTimerSetNextFireDate(local_.timer, CFAbsoluteTimeGetCurrent() + delay.count());
}

void RunLoop::scheduleTask(Task task) {
  std::scoped_lock lock(local_.mutex);
  local_.tasks.push_back({std::move(task)});
  local_.armOutsideRun();
}

void RunLoop::scheduleRepeatedTask(Task task) {
  std::scoped_lock lock(local_.mutex);
  local_.tasks.push_back({std::move(task), true});
  local_.armOutsideRun();
}

// UIApplicationMain owns the loop on iOS and run() is never entered, so
// queued tasks need the timer to reach them.
void RunLoop::LocalRunLoop::armOutsideRun() {
  if (!running.load(std::memory_order_relaxed)) {
    CFRunLoopTimerSetNextFireDate(timer, CFAbsoluteTimeGetCurrent());
  }
}

void RunLoop::scheduleFrameCallback(FrameCallback cb) {
  std::scoped_lock lock(local_.mutex);
  local_.frameCallback = std::move(cb);
}

// run() calls the frame callback on every turn, so a wake is a frame.
void RunLoop::requestFrame() { wake(); }

}  // namespace glim::shell
