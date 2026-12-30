# The native window resolves these fields and registers callbacks by name.
-keep class org.portico.window.PorticoActivity {
    org.portico.window.PorticoEditor porticoEditor;
    org.portico.window.PorticoAccessibility porticoAccessibility;
}
-keep class org.portico.window.PorticoEditor { *; }
-keep class org.portico.window.PorticoAccessibility { *; }
