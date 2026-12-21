# Without this manifest, hosts such as FL Studio give the plugin version 5 of Windows' comctl32.dll.
# That version lacks a function JUCE imports, so the plugin fails to load ("ordinal 345 not found").
file(STRINGS "${PLUGIN}" found REGEX "Microsoft.Windows.Common-Controls")
if(NOT found)
  message(FATAL_ERROR "${PLUGIN} has no Common Controls 6 manifest")
endif()
