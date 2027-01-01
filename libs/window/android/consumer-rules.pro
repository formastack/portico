# The native window resolves these fields and registers callbacks by name.
-keep class org.portico.window.PorticoActivity {
    org.portico.window.PorticoEditor porticoEditor;
    org.portico.window.PorticoAccessibility porticoAccessibility;
    native static void nativeBack(long);
    void updateBack(long);
    void updateImmersive(boolean);
}
-keep class org.portico.window.PorticoEditor { *; }
-keep class org.portico.window.PorticoAccessibility { *; }
