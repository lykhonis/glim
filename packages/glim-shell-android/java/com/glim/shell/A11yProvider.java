package com.glim.shell;

import android.content.ContentResolver;
import android.content.Context;
import android.database.ContentObserver;
import android.graphics.Rect;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.view.View;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityManager;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityNodeInfo.AccessibilityAction;
import android.view.accessibility.AccessibilityNodeProvider;
import java.nio.charset.StandardCharsets;

// TalkBack's view of the Glim surface: one virtual node per published
// element. Native code publishes the tree; a node's id is its index there,
// and what a screen reader does to it goes back as an A11yCommand.
final class A11yProvider extends AccessibilityNodeProvider {
  // As shell::A11yRole counts.
  private static final int TEXT = 1;
  private static final int HEADING = 2;
  private static final int SWITCH = 4;
  private static final int TEXT_FIELD = 6;
  private static final String[] CLASSES = {
    "android.view.ViewGroup", "android.widget.TextView", "android.widget.TextView",
    "android.widget.Button", "android.widget.Switch", "android.widget.SeekBar",
    "android.widget.EditText", "android.widget.ImageView",
  };
  private static final int CHECKED = 1;
  private static final int DISABLED = 2;
  private static final int ADJUSTABLE = 4;
  private static final int FOCUSED = 8;
  private static final int SECURE = 16;
  // As shell::A11yCommand counts.
  private static final int ACTIVATE = 0;
  private static final int INCREMENT = 1;
  private static final int DECREMENT = 2;
  private static final int FOCUS = 3;
  private static final int NONE = -1;
  private static boolean watching = false;

  private static final class Node {
    int parent;
    int role;
    int flags;
    String label;
    String value;
    Rect frame;
  }

  private final View surface;
  private final AccessibilityManager manager;
  private Node[] nodes = {};
  // The element under the screen reader's cursor, and under its finger.
  private int cursor = NONE;
  private int hovered = NONE;

  A11yProvider(View surface) {
    this.surface = surface;
    manager = surface.getContext().getSystemService(AccessibilityManager.class);
    surface.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_YES);
    surface.setAccessibilityDelegate(new View.AccessibilityDelegate() {
      @Override
      public AccessibilityNodeProvider getAccessibilityNodeProvider(View host) {
        return A11yProvider.this;
      }
    });
    watch(surface.getContext().getApplicationContext(), manager);
  }

  // Once per process: a recreated activity does not listen again.
  private static void watch(Context app, AccessibilityManager manager) {
    if (watching) return;
    watching = true;
    manager.addAccessibilityStateChangeListener(A11yProvider::nativeActive);
    nativeActive(manager.isEnabled());
    // "Remove animations" sets the animator scale to zero.
    final ContentResolver settings = app.getContentResolver();
    final String scale = Settings.Global.ANIMATOR_DURATION_SCALE;
    final Runnable read =
        () -> nativeReduceMotion(Settings.Global.getFloat(settings, scale, 1f) == 0f);
    settings.registerContentObserver(Settings.Global.getUriFor(scale), false,
        new ContentObserver(new Handler(Looper.getMainLooper())) {
          @Override
          public void onChange(boolean self) {
            read.run();
          }
        });
    read.run();
  }

  // Three ints per element (parent, role, flags) and four floats (its frame
  // in the surface's pixels).
  void publish(int[] shape, float[] frames, byte[][] labels, byte[][] values) {
    final Node[] next = new Node[labels.length];
    for (int i = 0; i < next.length; ++i) {
      final Node n = new Node();
      n.parent = shape[3 * i];
      n.role = shape[3 * i + 1];
      n.flags = shape[3 * i + 2];
      n.label = new String(labels[i], StandardCharsets.UTF_8);
      n.value = new String(values[i], StandardCharsets.UTF_8);
      n.frame = new Rect(
          Math.round(frames[4 * i]), Math.round(frames[4 * i + 1]),
          Math.round(frames[4 * i] + frames[4 * i + 2]),
          Math.round(frames[4 * i + 1] + frames[4 * i + 3]));
      next[i] = n;
    }
    final int before = focused();
    nodes = next;
    if (cursor >= nodes.length) cursor = NONE;
    if (hovered >= nodes.length) hovered = NONE;
    if (!manager.isEnabled()) return;
    final AccessibilityEvent changed = event(NONE, AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED);
    changed.setContentChangeTypes(AccessibilityEvent.CONTENT_CHANGE_TYPE_SUBTREE);
    send(changed);
    final int now = focused();
    if (now != NONE && now != before) send(event(now, AccessibilityEvent.TYPE_VIEW_FOCUSED));
  }

  // Touch exploration: a finger at a point of the surface, or off it. The
  // native queue takes the surface's input, so no view sees the hover.
  void hover(float x, float y, boolean over) {
    if (!manager.isTouchExplorationEnabled()) return;
    int at = NONE;
    for (int i = nodes.length - 1; over && at == NONE && i >= 0; --i) {
      if (nodes[i].frame.contains((int) x, (int) y)) at = i;
    }
    if (at == hovered) return;
    final int left = hovered;
    hovered = at;
    if (at != NONE) send(event(at, AccessibilityEvent.TYPE_VIEW_HOVER_ENTER));
    if (left != NONE) send(event(left, AccessibilityEvent.TYPE_VIEW_HOVER_EXIT));
  }

  @Override
  public AccessibilityNodeInfo createAccessibilityNodeInfo(int id) {
    if (id == View.NO_ID) {
      final AccessibilityNodeInfo info = AccessibilityNodeInfo.obtain(surface);
      surface.onInitializeAccessibilityNodeInfo(info);
      addChildren(info, NONE);
      return info;
    }
    if (id < 0 || id >= nodes.length) return null;
    final Node n = nodes[id];
    final AccessibilityNodeInfo info = AccessibilityNodeInfo.obtain(surface, id);
    info.setPackageName(surface.getContext().getPackageName());
    info.setClassName(CLASSES[n.role]);
    if (n.parent == NONE) {
      info.setParent(surface);
    } else {
      info.setParent(surface, n.parent);
    }
    addChildren(info, id);
    describe(info, n);
    final int[] origin = new int[2];
    surface.getLocationOnScreen(origin);
    final Rect frame = new Rect(n.frame);
    frame.offset(origin[0], origin[1]);
    info.setBoundsInScreen(frame);
    info.setVisibleToUser(surface.isShown());
    info.setEnabled((n.flags & DISABLED) == 0);
    info.setFocused((n.flags & FOCUSED) != 0);
    info.setAccessibilityFocused(id == cursor);
    info.addAction(id == cursor
        ? AccessibilityAction.ACTION_CLEAR_ACCESSIBILITY_FOCUS
        : AccessibilityAction.ACTION_ACCESSIBILITY_FOCUS);
    if (n.role > HEADING && n.role <= TEXT_FIELD) {
      info.setFocusable(true);
      info.addAction(AccessibilityAction.ACTION_FOCUS);
      info.setClickable(true);
      info.addAction(AccessibilityAction.ACTION_CLICK);
    }
    if ((n.flags & ADJUSTABLE) != 0) {
      info.setScrollable(true);
      info.addAction(AccessibilityAction.ACTION_SCROLL_FORWARD);
      info.addAction(AccessibilityAction.ACTION_SCROLL_BACKWARD);
    }
    return info;
  }

  private void addChildren(AccessibilityNodeInfo info, int parent) {
    for (int i = 0; i < nodes.length; ++i) {
      if (nodes[i].parent == parent) info.addChild(surface, i);
    }
  }

  private static void describe(AccessibilityNodeInfo info, Node n) {
    final boolean valued = !n.value.isEmpty();
    if (n.role == TEXT || n.role == HEADING) {
      info.setText(valued ? n.label + " " + n.value : n.label);
      if (n.role == HEADING && Build.VERSION.SDK_INT >= 28) info.setHeading(true);
    } else if (n.role == TEXT_FIELD) {
      info.setText(n.value);
      info.setEditable(true);
      info.setPassword((n.flags & SECURE) != 0);
      if (Build.VERSION.SDK_INT >= 26) {
        info.setHintText(n.label);
      } else {
        info.setContentDescription(n.label);
      }
    } else if (valued && Build.VERSION.SDK_INT >= 30) {
      info.setContentDescription(n.label);
      info.setStateDescription(n.value);
    } else {
      info.setContentDescription(valued ? n.label + ", " + n.value : n.label);
    }
    if (n.role == SWITCH) {
      info.setCheckable(true);
      info.setChecked((n.flags & CHECKED) != 0);
    }
  }

  @Override
  public boolean performAction(int id, int action, Bundle arguments) {
    if (id == View.NO_ID) return surface.performAccessibilityAction(action, arguments);
    if (id < 0 || id >= nodes.length) return false;
    switch (action) {
      case AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS:
        if (cursor == id) return false;
        cursor = id;
        surface.invalidate();
        send(event(id, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUSED));
        nativePerform(id, FOCUS);
        return true;
      case AccessibilityNodeInfo.ACTION_CLEAR_ACCESSIBILITY_FOCUS:
        if (cursor != id) return false;
        cursor = NONE;
        surface.invalidate();
        send(event(id, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED));
        return true;
      case AccessibilityNodeInfo.ACTION_FOCUS:
        nativePerform(id, FOCUS);
        return true;
      case AccessibilityNodeInfo.ACTION_CLICK:
        nativePerform(id, ACTIVATE);
        send(event(id, AccessibilityEvent.TYPE_VIEW_CLICKED));
        return true;
      case AccessibilityNodeInfo.ACTION_SCROLL_FORWARD:
        nativePerform(id, INCREMENT);
        return true;
      case AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD:
        nativePerform(id, DECREMENT);
        return true;
      default:
        return false;
    }
  }

  @Override
  public AccessibilityNodeInfo findFocus(int kind) {
    final int at = kind == AccessibilityNodeInfo.FOCUS_ACCESSIBILITY ? cursor : focused();
    return at == NONE ? null : createAccessibilityNodeInfo(at);
  }

  private int focused() {
    for (int i = 0; i < nodes.length; ++i) {
      if ((nodes[i].flags & FOCUSED) != 0) return i;
    }
    return NONE;
  }

  private AccessibilityEvent event(int id, int type) {
    final AccessibilityEvent e = AccessibilityEvent.obtain(type);
    e.setPackageName(surface.getContext().getPackageName());
    if (id == NONE) {
      e.setSource(surface);
    } else {
      e.setSource(surface, id);
      e.setClassName(CLASSES[nodes[id].role]);
      e.setContentDescription(nodes[id].label);
    }
    return e;
  }

  private void send(AccessibilityEvent e) {
    if (manager.isEnabled()) surface.getParent().requestSendAccessibilityEvent(surface, e);
  }

  private static native void nativeActive(boolean active);
  private static native void nativeReduceMotion(boolean reduce);
  private static native void nativePerform(int index, int command);
}
