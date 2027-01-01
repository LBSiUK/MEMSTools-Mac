# Shared settings for the MEMS Tools Wine setup. Source this; do not run it.
export MEMS_HOME="$HOME/MEMSTools"
export WINEPREFIX="$MEMS_HOME/prefix"
export WINE="$MEMS_HOME/wine/bin/wine"
export WINESERVER="$MEMS_HOME/wine/bin/wineserver"
export WINEDLLOVERRIDES="mscoree,mshtml="
: "${WINEDEBUG:=-all}"; export WINEDEBUG
# Serial shim: custom baud rates (10400 for the K-line) on macOS. See src/serialfix.c.
export DYLD_INSERT_LIBRARIES="$MEMS_HOME/bin/libserialfix.dylib"
export SERIALFIX_LOG="$MEMS_HOME/logs/serialfix.log"
