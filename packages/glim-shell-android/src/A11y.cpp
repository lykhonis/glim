#include <glim/shell/A11y.h>
#include <glim/shell/RunLoop.h>
#include <glim/shell/Window.h>
#include <jni.h>

#include <atomic>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "App.h"
#include "WindowRegistry.h"

namespace glim::shell {

namespace {

// TalkBack's calls arrive on the UI thread (A11yProvider.java) and run on
// the native thread, where the tree and the app's handler live.
struct Bridge {
  std::vector<A11yElement> elements;
  A11yPerform perform;
  std::optional<RunLoop> loop;
  std::atomic<bool> active = false;
  std::atomic<bool> reduceMotion = false;
};

Bridge& bridge() {
  static Bridge b;
  return b;
}

void setActive(JNIEnv*, jclass, jboolean active) {
  Bridge& b = bridge();
  b.active = active == JNI_TRUE;
  // The host publishes on its next frame, so ask for one.
  b.loop->scheduleTask([](RunLoop::TaskContext&) { RunLoop().requestFrame(); });
}

void setReduceMotion(JNIEnv*, jclass, jboolean reduce) {
  Bridge& b = bridge();
  b.reduceMotion = reduce == JNI_TRUE;
  b.loop->scheduleTask([](RunLoop::TaskContext&) {
    const std::vector<Window*> shown = detail::shownWindows();
    for (Window* w : shown) w->dispatch(Event(EventType::A11yPrefsChanged));
  });
}

void perform(JNIEnv*, jclass, jint index, jint command) {
  bridge().loop->scheduleTask([index, command](RunLoop::TaskContext&) {
    // A copy: the command may replace the handler.
    const A11yPerform run = bridge().perform;
    if (run) run(index, static_cast<A11yCommand>(command));
  });
}

jbyteArray bytes(JNIEnv* env, const std::string& s) {
  const auto n = static_cast<jsize>(s.size());
  jbyteArray out = env->NewByteArray(n);
  env->SetByteArrayRegion(out, 0, n, reinterpret_cast<const jbyte*>(s.data()));
  return out;
}

int flagsOf(const A11yElement& e) {
  return (e.checked ? 1 : 0) | (e.disabled ? 2 : 0) | (e.adjustable ? 4 : 0) | (e.focused ? 8 : 0) |
         (e.secure ? 16 : 0);
}

void publishToJava(JNIEnv* env, jobject activity, const std::vector<A11yElement>& elements) {
  const auto n = static_cast<jsize>(elements.size());
  const float r = detail::pixelRatio();
  std::vector<jint> shape;
  std::vector<jfloat> frames;
  jclass byteArray = env->FindClass("[B");
  jobjectArray labels = env->NewObjectArray(n, byteArray, nullptr);
  jobjectArray values = env->NewObjectArray(n, byteArray, nullptr);
  jsize i = 0;
  for (const A11yElement& e : elements) {
    shape.insert(shape.end(), {e.parent, static_cast<jint>(e.role), flagsOf(e)});
    const Rect& f = e.frame;
    frames.insert(frames.end(), {f.origin.x * r, f.origin.y * r, f.size.x * r, f.size.y * r});
    jbyteArray label = bytes(env, e.label);
    jbyteArray value = bytes(env, e.value);
    env->SetObjectArrayElement(labels, i, label);
    env->SetObjectArrayElement(values, i, value);
    env->DeleteLocalRef(label);
    env->DeleteLocalRef(value);
    ++i;
  }
  jintArray shapes = env->NewIntArray(3 * n);
  env->SetIntArrayRegion(shapes, 0, 3 * n, shape.data());
  jfloatArray boxes = env->NewFloatArray(4 * n);
  env->SetFloatArrayRegion(boxes, 0, 4 * n, frames.data());
  jclass activityClass = env->GetObjectClass(activity);
  jmethodID publish = env->GetMethodID(activityClass, "publishA11y", "([I[F[[B[[B)V");
  if (publish) env->CallVoidMethod(activity, publish, shapes, boxes, labels, values);
  for (jobject ref :
       {static_cast<jobject>(shapes),
        static_cast<jobject>(boxes),
        static_cast<jobject>(labels),
        static_cast<jobject>(values),
        static_cast<jobject>(byteArray),
        static_cast<jobject>(activityClass)})
    env->DeleteLocalRef(ref);
}

}  // namespace

void detail::hoverA11y(float x, float y, bool over) {
  if (!bridge().active) return;
  withJni([&](JNIEnv* env, jobject activity) {
    jclass activityClass = env->GetObjectClass(activity);
    jmethodID hover = env->GetMethodID(activityClass, "hoverA11y", "(FFZ)V");
    if (hover) env->CallVoidMethod(activity, hover, x, y, static_cast<jboolean>(over));
    env->DeleteLocalRef(activityClass);
  });
}

void Window::setA11y(std::vector<A11yElement> elements) {
  Bridge& b = bridge();
  if (elements == b.elements) return;
  b.elements = std::move(elements);
  detail::withJni([&](JNIEnv* env, jobject activity) { publishToJava(env, activity, b.elements); });
}

void Window::setA11yPerform(A11yPerform handler) {
  Bridge& b = bridge();
  b.perform = std::move(handler);
  if (!b.perform) return;
  // Once per app run: a recreated activity brings a new thread and view.
  b.elements.clear();
  b.loop.emplace();
  detail::withJni([](JNIEnv* env, jobject activity) {
    jclass provider = detail::appClass(env, activity, "com.glim.shell.A11yProvider");
    if (!provider) return;
    const JNINativeMethod methods[] = {
      {"nativeActive", "(Z)V", reinterpret_cast<void*>(setActive)},
      {"nativeReduceMotion", "(Z)V", reinterpret_cast<void*>(setReduceMotion)},
      {"nativePerform", "(II)V", reinterpret_cast<void*>(perform)},
    };
    env->RegisterNatives(provider, methods, sizeof(methods) / sizeof(methods[0]));
    jmethodID start = env->GetMethodID(env->GetObjectClass(activity), "startA11y", "()V");
    if (start) env->CallVoidMethod(activity, start);
  });
}

bool Window::a11yActive() const { return bridge().active; }

A11yPrefs Window::a11yPrefs() const { return {.reduceMotion = bridge().reduceMotion}; }

}  // namespace glim::shell
