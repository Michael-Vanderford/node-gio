{
  "targets": [
    {
      "target_name": "gio",
      "sources": [ "src/gio.cc" ],
      "include_dirs": [
        "<!@(node -p \"require('node-addon-api').include_dir\")"
      ],
      "defines": [ "NAPI_DISABLE_CPP_EXCEPTIONS" ],
      "cflags_cc": [ "<!(pkg-config --cflags gio-2.0 gobject-2.0 glib-2.0 tracker-sparql-3.0 2>/dev/null || pkg-config --cflags gio-2.0 gobject-2.0 glib-2.0 2>/dev/null || true)" ],
      "libraries": [ "<!(pkg-config --libs gio-2.0 gobject-2.0 glib-2.0 tracker-sparql-3.0 2>/dev/null || pkg-config --libs gio-2.0 gobject-2.0 glib-2.0 2>/dev/null || true)" ]
    }
  ]
}
