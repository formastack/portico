package org.portico.window;

import android.app.NativeActivity;
import android.graphics.Insets;
import android.os.Bundle;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.accessibility.AccessibilityNodeProvider;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

/**
 * Framework services for a native Portico window. NativeActivity continues
 * to own the surface, input queue and saved state. No Java drawing loop.
 */
public class PorticoActivity extends NativeActivity {
    // NativeActivity starts the glue thread inside super.onCreate().
    final PorticoEditor porticoEditor = new PorticoEditor();
    final PorticoAccessibility porticoAccessibility = new PorticoAccessibility();
    private View nativeContent;
    private OnBackInvokedCallback backCallback;
    private boolean resumed;

    private static native void nativeBack(long session);

    // Called from the native glue looper. Keep the dispatcher and its
    // registration on the Activity thread. Each callback owns one cookie.
    final void updateBack(long session) {
        runOnUiThread(() -> {
            clearBack();
            if (session == 0 || !resumed || isFinishing() || isDestroyed()) return;
            backCallback = () -> nativeBack(session);
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                    OnBackInvokedDispatcher.PRIORITY_DEFAULT, backCallback);
        });
    }

    final void updateImmersive(boolean enabled) {
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) return;
            var controller = getWindow().getInsetsController();
            if (controller == null) return;
            if (enabled) {
                controller.setSystemBarsBehavior(
                        android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.systemBars());
            } else {
                controller.setSystemBarsBehavior(android.view.WindowInsetsController.BEHAVIOR_DEFAULT);
                controller.show(WindowInsets.Type.systemBars());
            }
        });
    }

    private void clearBack() {
        if (backCallback != null) {
            getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback(backCallback);
            backCallback = null;
        }
    }

    @SuppressWarnings("deprecation")
    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().setDecorFitsSystemWindows(false);
        ViewGroup root = findViewById(android.R.id.content);
        nativeContent = root.getChildAt(0);
        ServicesView services = new ServicesView();
        porticoEditor.attach(services);
        porticoAccessibility.attach(services);
        root.addView(services, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
        services.requestFocus();
        services.requestApplyInsets();
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
    }

    @Override protected void onPause() {
        resumed = false;
        clearBack();
        super.onPause();
    }

    @Override protected void onDestroy() {
        resumed = false;
        clearBack();
        porticoEditor.detach();
        porticoAccessibility.detach();
        super.onDestroy();
    }

    private final class ServicesView extends View {
        ServicesView() {
            super(PorticoActivity.this);
            setFocusableInTouchMode(true);
            setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_YES);
        }

        @Override public boolean onCheckIsTextEditor() {
            return porticoEditor.onCheckIsTextEditor();
        }

        @Override public InputConnection onCreateInputConnection(EditorInfo info) {
            return porticoEditor.onCreateInputConnection(info);
        }

        @Override public AccessibilityNodeProvider getAccessibilityNodeProvider() {
            return porticoAccessibility;
        }

        @Override public boolean dispatchHoverEvent(MotionEvent event) {
            return porticoAccessibility.dispatchHoverEvent(event) || super.dispatchHoverEvent(event);
        }

        @Override public WindowInsets onApplyWindowInsets(WindowInsets insets) {
            // NativeActivity forwards its content view's layout to the NDK as
            // APP_CMD_CONTENT_RECT_CHANGED. Keep the surface and provider full size.
            Insets safe = insets.getInsets(WindowInsets.Type.systemBars()
                    | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
            if (nativeContent != null
                    && nativeContent.getLayoutParams() instanceof ViewGroup.MarginLayoutParams p) {
                if (p.leftMargin != safe.left || p.topMargin != safe.top
                        || p.rightMargin != safe.right || p.bottomMargin != safe.bottom) {
                    p.setMargins(safe.left, safe.top, safe.right, safe.bottom);
                    nativeContent.setLayoutParams(p);
                }
            }
            return insets;
        }
    }
}
