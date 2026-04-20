#!/bin/bash

# NAME="gio"
# PKG="gio-2.0 gobject-2.0 glib-2.0"
# SRC="src/gio.cc"
# SOURCES_JSON="\"$SRC\""

# generate_binding_gyp() {
#   cat > binding.gyp << EOF
# {
#   "targets": [
#     {
#       "target_name": "$NAME",
#       "sources": [ $SOURCES_JSON ],
#       "include_dirs": [
#         "<!(node -p \"require('node-addon-api').include\")"
#       ],
#       "cflags_cc": [ "<!(pkg-config --cflags $PKG 2>/dev/null || true)" ],
#       "libraries": [ "<!(pkg-config --libs $PKG 2>/dev/null || true)" ],
#       "defines": [ "NAPI_DISABLE_CPP_EXCEPTIONS" ]
#     }
#   ]
# }
# EOF
# }

# if [ "$1" = "clean" ]; then
#   echo "Cleaning build artifacts..."
#   node-gyp clean || true
#   rm -f binding.gyp
#   rm -rf build
#   exit 0
# fi

# # Generate binding.gyp file
# generate_binding_gyp

# # Run the node-gyp build
# if ! command -v node-gyp >/dev/null 2>&1; then
#   echo "node-gyp not found. Install with: npm i -g node-gyp"
#   exit 1
# fi

npx node-gyp configure build --target=37.10.3 --dist-url=https://electronjs.org/headers