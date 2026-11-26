#pragma once

#include <string>
#include <vector>

namespace f2s {

enum class SearchEngine {
    DuckDuckGo = 0,
    Google = 1,
    Wikipedia = 2,
    Bing = 3
};

struct Bookmark {
    std::string title;
    std::string url;
};

struct HistoryEntry {
    std::string title;
    std::string url;
};

struct BrowserSettings {
    bool darkMode = true;
    bool bottomToolbar = true; // Iconic Firefox for Android (Fenix) default
    bool preferWebKit = true;  // Use Switch native WebKit Applet for full JS/YouTube support
    SearchEngine searchEngine = SearchEngine::DuckDuckGo;
};

struct PersistentData {
    BrowserSettings settings;
    std::vector<Bookmark> bookmarks;
    std::vector<HistoryEntry> history;
};

const char* searchEngineName(SearchEngine engine);
std::string buildSearchUrl(SearchEngine engine, const std::string& query);

// Load persistent data from disk; populates sensible defaults if file does not exist.
PersistentData loadPersistentData(const std::string& path);

// Save persistent data to disk.
bool savePersistentData(const std::string& path, const PersistentData& data);

} // namespace f2s
