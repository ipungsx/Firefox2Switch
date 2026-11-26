#pragma once

#include <string>

namespace f2s {

namespace platform {

// Initialize platform services (Switch: romfs, sockets, pl; Desktop: no-op).
bool init();

// Cleanly shut down platform services.
void shutdown();

// Returns the base directory for bundled fonts (romfs:/fonts on Switch).
std::string fontBasePath();

// Returns the persistent data file path (sdmc:/switch/Firefox2Switch/data.json on Switch).
std::string dataFilePath();

// Ensure parent directories for dataFilePath() exist.
void ensureDataDir();

// Opens the native Nintendo Switch software keyboard (swkbd).
// On desktop builds, returns false so the UI uses its built-in text input overlay.
bool showNativeKeyboard(const std::string& header,
                        const std::string& guide,
                        const std::string& initialText,
                        std::string& outText);

// Launches Nintendo Switch's built-in WebKit Web Applet for full JS/media websites.
// Returns true if launched successfully, false if unavailable (e.g. desktop or applet error).
bool launchWebApplet(const std::string& url, std::string& errorOut);

// Returns true when compiled for Nintendo Switch.
bool isSwitch();

} // namespace platform

} // namespace f2s
