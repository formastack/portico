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

/**
 * Framework services for a native Portico window. NativeActivity continues
 * to own the surface, input queue and saved state. No Java drawing loop.
 */
public class PorticoActivity extends NativeActivity {
    // NativeActivity starts the glue thread inside super.onCreate().
    final PorticoEditor porticoEditor = new PorticoEditor();
    final PorticoAccessibility porticoAccessibility = new PorticoAccessibility();
    private View nativeContent;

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

    @Override protected void onDestroy() {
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
