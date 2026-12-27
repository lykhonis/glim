package com.glim.a11y;

import android.accessibilityservice.AccessibilityServiceInfo;
import android.app.Activity;
import android.app.Instrumentation;
import android.app.UiAutomation;
import android.graphics.Rect;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityNodeInfo;
import java.util.function.BooleanSupplier;
import java.util.function.Predicate;

// Reads and drives classic's accessibility tree as a screen reader does,
// through the system. Run by tools/android-a11y-e2e.mjs over a started app.
public final class Probe extends Instrumentation {
  private static final long WAIT_MS = 60000;
  private static final String BUTTON = "android.widget.Button";
  private static final String SLIDER = "android.widget.SeekBar";
  private static final String FIELD = "android.widget.EditText";

  private UiAutomation ui;
  private volatile String hovered = "";

  @Override
  public void onCreate(Bundle arguments) {
    super.onCreate(arguments);
    start();
  }

  @Override
  public void onStart() {
    final Bundle result = new Bundle();
    try {
      run();
      result.putString("glim", "ok");
    } catch (AssertionError e) {
      result.putString("glim", "FAIL: " + e.getMessage());
    }
    finish(Activity.RESULT_OK, result);
  }

  private void run() {
    ui = getUiAutomation();
    ui.setOnAccessibilityEventListener(e -> {
      if (e.getEventType() == AccessibilityEvent.TYPE_VIEW_HOVER_ENTER) {
        hovered = String.valueOf(e.getContentDescription());
      }
    });

    act(BUTTON, "Settings", AccessibilityNodeInfo.ACTION_CLICK);
    until("opened Settings from the tree", () -> "0.5".equals(value("Shadow size")));

    act(SLIDER, "Shadow size", AccessibilityNodeInfo.ACTION_SCROLL_FORWARD);
    until("stepped Shadow size up", () -> "0.75".equals(value("Shadow size")));
    act(SLIDER, "Shadow size", AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD);
    until("stepped Shadow size down", () -> "0.5".equals(value("Shadow size")));

    // The reader's cursor takes the app's focus with it.
    act(SLIDER, "Shadow darkness", AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS);
    until("put both focuses on Shadow darkness", () -> {
      final AccessibilityNodeInfo n = find(SLIDER, "Shadow darkness");
      return n != null && n.isAccessibilityFocused() && n.isFocused();
    });

    act(BUTTON, "Done", AccessibilityNodeInfo.ACTION_CLICK);
    until("closed Settings", () -> find(SLIDER, "Shadow size") == null);

    exploreByTouch("Save");

    final AccessibilityNodeInfo password = need(FIELD, "Password");
    if (!password.isPassword()) throw new AssertionError("Password reads as plain text");
    act(FIELD, "Title", AccessibilityNodeInfo.ACTION_CLICK);
    until("focused Title", () -> need(FIELD, "Title").isFocused());
  }

  // A finger over an element announces it.
  private void exploreByTouch(String label) {
    final AccessibilityServiceInfo info = ui.getServiceInfo();
    info.flags |= AccessibilityServiceInfo.FLAG_REQUEST_TOUCH_EXPLORATION_MODE;
    ui.setServiceInfo(info);
    final Rect at = new Rect();
    need(BUTTON, label).getBoundsInScreen(at);
    until("announced " + label + " under a finger", () -> {
      hover(MotionEvent.ACTION_HOVER_ENTER, at);
      hover(MotionEvent.ACTION_HOVER_MOVE, at);
      hover(MotionEvent.ACTION_HOVER_EXIT, at);
      return label.equals(hovered);
    });
  }

  private void hover(int action, Rect at) {
    final long now = SystemClock.uptimeMillis();
    final MotionEvent e =
        MotionEvent.obtain(now, now, action, at.exactCenterX(), at.exactCenterY(), 0);
    e.setSource(InputDevice.SOURCE_TOUCHSCREEN);
    ui.injectInputEvent(e, true);
    e.recycle();
  }

  private void act(String type, String label, int action) {
    until("performed action " + action + " on " + label, () -> {
      final AccessibilityNodeInfo n = find(type, label);
      return n != null && n.performAction(action);
    });
  }

  private String value(String slider) {
    final AccessibilityNodeInfo n = find(SLIDER, slider);
    return n == null ? "" : String.valueOf(n.getStateDescription());
  }

  private AccessibilityNodeInfo need(String type, String label) {
    until("published " + label, () -> find(type, label) != null);
    final AccessibilityNodeInfo n = find(type, label);
    if (n == null) throw new AssertionError(label + " left the tree");
    return n;
  }

  private AccessibilityNodeInfo find(String type, String label) {
    // Nodes are cached, and only an event clears one.
    if (android.os.Build.VERSION.SDK_INT >= 34) ui.clearCache();
    return search(ui.getRootInActiveWindow(),
        n -> type.contentEquals(n.getClassName()) && label.equals(name(n)));
  }

  private static String name(AccessibilityNodeInfo n) {
    final CharSequence name = FIELD.contentEquals(n.getClassName())
        ? n.getHintText() : n.getContentDescription();
    return String.valueOf(name);
  }

  private static AccessibilityNodeInfo search(
      AccessibilityNodeInfo n, Predicate<AccessibilityNodeInfo> wanted) {
    if (n == null || (n.getClassName() != null && wanted.test(n))) return n;
    for (int i = 0; i < n.getChildCount(); ++i) {
      final AccessibilityNodeInfo found = search(n.getChild(i), wanted);
      if (found != null) return found;
    }
    return null;
  }

  private static void until(String what, BooleanSupplier done) {
    final long end = SystemClock.uptimeMillis() + WAIT_MS;
    while (!done.getAsBoolean()) {
      if (SystemClock.uptimeMillis() > end) throw new AssertionError("never " + what);
      SystemClock.sleep(200);
    }
  }
}
