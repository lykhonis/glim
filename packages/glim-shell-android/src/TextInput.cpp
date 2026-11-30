#include <android/input.h>
#include <android/keycodes.h>
#include <glim/shell/ClipboardEdits.h>
#include <glim/shell/ImeEdits.h>
#include <glim/shell/RunLoop.h>
#include <glim/shell/TextKeys.h>
#include <glim/shell/Utf16.h>
#include <glim/shell/Window.h>
#include <jni.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "App.h"

namespace glim::shell {

namespace {

// The IME's calls arrive on the UI thread and run on the native thread,
// where the field state and callback live.
struct Ime {
  TextInputState state;
  TextInputCallback callback;
  std::optional<RunLoop> loop;
  bool registered = false;
};

Ime& ime() {
  static Ime i;
  return i;
}

using Edit = std::function<std::vector<TextInputChange>(const TextInputState&)>;

void post(Edit edit) {
  Ime& i = ime();
  if (!i.loop) return;
  i.loop->scheduleTask([edit = std::move(edit)](RunLoop::TaskContext&) {
    Ime& in = ime();
    if (!in.state.active || !in.callback) return;
    for (const TextInputChange& c : edit(in.state)) in.callback(c);
  });
}

std::string utf8(JNIEnv* env, jstring s) {
  const char* c = env->GetStringUTFChars(s, nullptr);
  std::string out = c ? c : "";
  env->ReleaseStringUTFChars(s, c);
  return out;
}

void compose(JNIEnv* env, jclass, jstring text) {
  post([t = utf8(env, text)](const TextInputState& s) { return imeCompose(s, t); });
}

void commit(JNIEnv* env, jclass, jstring text) {
  post([t = utf8(env, text)](const TextInputState& s) { return imeCommit(s, t); });
}

void finishComposing(JNIEnv*, jclass) {
  post([](const TextInputState& s) {
    return s.marked ? std::vector<TextInputChange>{{.op = TextInputOp::Unmark}}
                    : std::vector<TextInputChange>{};
  });
}

void select(JNIEnv*, jclass, jint start, jint end) {
  post([start, end](const TextInputState& s) {
    return imeSelect(s, static_cast<std::size_t>(start), static_cast<std::size_t>(end));
  });
}

void deleteSurrounding(JNIEnv*, jclass, jint before, jint after) {
  post([before, after](const TextInputState& s) {
    return imeDeleteSurrounding(
      s, static_cast<std::size_t>(before), static_cast<std::size_t>(after)
    );
  });
}

// Up and Down stay focus moves: a TV remote's D-pad sends the same codes,
// and a single-line field must not trap it.
std::optional<TextKey> textKey(int32_t keyCode) {
  switch (keyCode) {
    case AKEYCODE_DPAD_LEFT:
      return TextKey::Left;
    case AKEYCODE_DPAD_RIGHT:
      return TextKey::Right;
    case AKEYCODE_MOVE_HOME:
      return TextKey::Home;
    case AKEYCODE_MOVE_END:
      return TextKey::End;
    case AKEYCODE_DEL:
      return TextKey::Backspace;
    case AKEYCODE_FORWARD_DEL:
      return TextKey::Delete;
    case AKEYCODE_INSERT:
      return TextKey::Insert;
    case AKEYCODE_A:
      return TextKey::A;
    case AKEYCODE_C:
      return TextKey::C;
    case AKEYCODE_V:
      return TextKey::V;
    case AKEYCODE_X:
      return TextKey::X;
    case AKEYCODE_Y:
      return TextKey::Y;
    case AKEYCODE_Z:
      return TextKey::Z;
    default:
      return std::nullopt;
  }
}

// Hardware keys reach native code through the input queue, and keys an
// IME passes on through its InputConnection; both map here.
std::optional<TextKeyCommand> keyCommand(int32_t keyCode, int32_t metaState) {
  const std::optional<TextKey> key = textKey(keyCode);
  if (!key) return std::nullopt;
  return textKeyCommand({
    .key = *key,
    .shift = (metaState & AMETA_SHIFT_ON) != 0,
    .ctrl = (metaState & AMETA_CTRL_ON) != 0,
    .alt = (metaState & AMETA_ALT_ON) != 0,
  });
}

void postKey(const TextKeyCommand& command) {
  post([command](const TextInputState& s) { return textKeyEdits(s, command); });
}

jboolean key(JNIEnv*, jclass, jint keyCode, jint metaState) {
  const std::optional<TextKeyCommand> command = keyCommand(keyCode, metaState);
  if (command) postKey(*command);
  return command ? JNI_TRUE : JNI_FALSE;
}

void selectAll(JNIEnv*, jclass) {
  post([](const TextInputState&) {
    return std::vector<TextInputChange>{{.op = TextInputOp::SelectAll}};
  });
}

void cut(JNIEnv*, jclass) {
  post([](const TextInputState& s) { return cutSelection(s); });
}

void copy(JNIEnv*, jclass) {
  post([](const TextInputState& s) {
    copySelection(s);
    return std::vector<TextInputChange>{};
  });
}

void paste(JNIEnv*, jclass) {
  post([](const TextInputState&) { return pasteClipboard(); });
}

// App classes are not visible to FindClass off the UI thread; the
// activity's class loader finds them.
void registerNatives(JNIEnv* env, jobject activity) {
  jclass activityClass = env->GetObjectClass(activity);
  jmethodID getLoader =
    env->GetMethodID(activityClass, "getClassLoader", "()Ljava/lang/ClassLoader;");
  jobject loader = env->CallObjectMethod(activity, getLoader);
  jclass loaderClass = env->GetObjectClass(loader);
  jmethodID load =
    env->GetMethodID(loaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
  jstring name = env->NewStringUTF("com.glim.shell.TextInputView");
  auto view = static_cast<jclass>(env->CallObjectMethod(loader, load, name));
  if (!view) return;
  const JNINativeMethod methods[] = {
    {"nativeCompose", "(Ljava/lang/String;)V", reinterpret_cast<void*>(compose)},
    {"nativeCommit", "(Ljava/lang/String;)V", reinterpret_cast<void*>(commit)},
    {"nativeFinishComposing", "()V", reinterpret_cast<void*>(finishComposing)},
    {"nativeSelect", "(II)V", reinterpret_cast<void*>(select)},
    {"nativeDeleteSurrounding", "(II)V", reinterpret_cast<void*>(deleteSurrounding)},
    {"nativeKey", "(II)Z", reinterpret_cast<void*>(key)},
    {"nativeSelectAll", "()V", reinterpret_cast<void*>(selectAll)},
    {"nativeCut", "()V", reinterpret_cast<void*>(cut)},
    {"nativeCopy", "()V", reinterpret_cast<void*>(copy)},
    {"nativePaste", "()V", reinterpret_cast<void*>(paste)},
  };
  env->RegisterNatives(view, methods, sizeof(methods) / sizeof(methods[0]));
}

// Java strings are UTF-16, so the field crosses with UTF-16 positions.
void publishToJava(JNIEnv* env, jobject activity, const TextInputState& s) {
  jclass activityClass = env->GetObjectClass(activity);
  jmethodID publish = env->GetMethodID(activityClass, "publishText", "(ZZLjava/lang/String;II)V");
  if (!publish) return;
  jstring value = env->NewStringUTF(s.text.c_str());
  const auto a = static_cast<jint>(utf16Units(s.text, s.selection.start));
  const auto b = static_cast<jint>(utf16Units(s.text, s.selection.start + s.selection.length));
  env->CallVoidMethod(activity, publish, s.active, s.secure, value, a, b);
  env->DeleteLocalRef(value);
}

}  // namespace

bool detail::editKey(int32_t action, int32_t keyCode, int32_t metaState) {
  if (!ime().state.active) return false;
  const std::optional<TextKeyCommand> command = keyCommand(keyCode, metaState);
  if (command && action == AKEY_EVENT_ACTION_DOWN) postKey(*command);
  return command.has_value();
}

void detail::typeKey(int32_t keyCode, int32_t metaState) {
  if (!ime().state.active || (metaState & AMETA_CTRL_ON) != 0) return;
  withJni([&](JNIEnv* env, jobject) {
    jclass keyEvent = env->FindClass("android/view/KeyEvent");
    jmethodID make = env->GetMethodID(keyEvent, "<init>", "(II)V");
    jmethodID unicode = env->GetMethodID(keyEvent, "getUnicodeChar", "(I)I");
    jobject event = env->NewObject(keyEvent, make, jint{0}, jint{keyCode});
    const jint c = env->CallIntMethod(event, unicode, jint{metaState});
    // Controls (Enter, Tab, Del) and dead keys type nothing.
    if (c < 0x20 || c == 0x7f || c > 0xffff) return;
    const auto unit = static_cast<jchar>(c);
    jstring text = env->NewString(&unit, 1);
    post([t = utf8(env, text)](const TextInputState& s) { return imeCommit(s, t); });
  });
}

void Window::setTextInput(TextInputState state) {
  Ime& i = ime();
  const bool changed = !sameTextInput(state, i.state);
  i.state = std::move(state);
  if (!changed) return;
  detail::withJni([&](JNIEnv* env, jobject activity) {
    if (!i.registered) {
      registerNatives(env, activity);
      i.registered = true;
    }
    publishToJava(env, activity, i.state);
  });
}

void Window::setTextInputCallback(TextInputCallback callback) {
  Ime& i = ime();
  i.callback = std::move(callback);
  if (!i.loop) i.loop.emplace();
}

}  // namespace glim::shell
