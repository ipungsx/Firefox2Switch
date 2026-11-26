#include "storage.hpp"
#include "html_parser.hpp"

#include <fstream>
#include <sstream>

namespace f2s {

namespace {

std::string escapeField(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '|') out += "\\p";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') continue;
        else out.push_back(c);
    }
    return out;
}

std::string unescapeField(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char next = s[i + 1];
            if (next == '\\') out.push_back('\\');
            else if (next == 'p') out.push_back('|');
            else if (next == 'n') out.push_back('\n');
            else out.push_back(next);
            ++i;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::vector<std::string> splitPipe(const std::string& line) {
    std::vector<std::string> parts;
    std::string cur;
    for (char c : line) {
        if (c == '|') {
            parts.push_back(unescapeField(cur));
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    parts.push_back(unescapeField(cur));
    return parts;
}

PersistentData defaultData() {
    PersistentData data;
    data.settings.darkMode = true;
    data.settings.bottomToolbar = true;
    data.settings.preferWebKit = true;
    data.settings.searchEngine = SearchEngine::DuckDuckGo;

    data.bookmarks = {
        {"YouTube", "https://m.youtube.com/"},
        {"DuckDuckGo", "https://lite.duckduckgo.com/lite/"},
        {"Wikipedia", "https://en.m.wikipedia.org/wiki/Main_Page"},
        {"Google", "https://www.google.com/"},
        {"Mozilla Firefox", "https://www.mozilla.org/en-US/firefox/"},
        {"Switchbrew Wiki", "https://switchbrew.org/wiki/Main_Page"},
        {"GitHub", "https://github.com/"},
        {"Hacker News", "https://news.ycombinator.com/"},
    };
    return data;
}

} // namespace

const char* searchEngineName(SearchEngine engine) {
    switch (engine) {
        case SearchEngine::DuckDuckGo: return "DuckDuckGo";
        case SearchEngine::Google:     return "Google";
        case SearchEngine::Wikipedia:  return "Wikipedia";
        case SearchEngine::Bing:       return "Bing";
    }
    return "DuckDuckGo";
}

std::string buildSearchUrl(SearchEngine engine, const std::string& query) {
    std::string encoded = urlEncode(query);
    switch (engine) {
        case SearchEngine::DuckDuckGo:
            // DuckDuckGo HTML endpoint works great in lightweight readers and WebKit alike
            return "https://lite.duckduckgo.com/lite/?q=" + encoded;
        case SearchEngine::Google:
            return "https://www.google.com/search?q=" + encoded;
        case SearchEngine::Wikipedia:
            return "https://en.m.wikipedia.org/w/index.php?search=" + encoded;
        case SearchEngine::Bing:
            return "https://www.bing.com/search?q=" + encoded;
    }
    return "https://lite.duckduckgo.com/lite/?q=" + encoded;
}

PersistentData loadPersistentData(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        return defaultData();
    }

    PersistentData data;
    bool hasBookmarks = false;
    std::string line;

    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        auto parts = splitPipe(line);
        if (parts.empty()) continue;

        if (parts[0] == "SET" && parts.size() >= 3) {
            if (parts[1] == "darkMode") data.settings.darkMode = (parts[2] == "1");
            else if (parts[1] == "bottomToolbar") data.settings.bottomToolbar = (parts[2] == "1");
            else if (parts[1] == "preferWebKit") data.settings.preferWebKit = (parts[2] == "1");
            else if (parts[1] == "searchEngine") {
                int idx = std::atoi(parts[2].c_str());
                if (idx >= 0 && idx <= 3) {
                    data.settings.searchEngine = static_cast<SearchEngine>(idx);
                }
            }
        } else if (parts[0] == "BM" && parts.size() >= 3) {
            hasBookmarks = true;
            data.bookmarks.push_back({parts[1], parts[2]});
        } else if (parts[0] == "HIST" && parts.size() >= 3) {
            data.history.push_back({parts[1], parts[2]});
        }
    }

    if (!hasBookmarks && data.bookmarks.empty()) {
        data.bookmarks = defaultData().bookmarks;
    }
    return data;
}

bool savePersistentData(const std::string& path, const PersistentData& data) {
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    out << "# Firefox2Switch Data v1\n";
    out << "SET|darkMode|" << (data.settings.darkMode ? "1" : "0") << "\n";
    out << "SET|bottomToolbar|" << (data.settings.bottomToolbar ? "1" : "0") << "\n";
    out << "SET|preferWebKit|" << (data.settings.preferWebKit ? "1" : "0") << "\n";
    out << "SET|searchEngine|" << static_cast<int>(data.settings.searchEngine) << "\n";

    for (const auto& bm : data.bookmarks) {
        out << "BM|" << escapeField(bm.title) << "|" << escapeField(bm.url) << "\n";
    }

    constexpr size_t kMaxHistorySave = 60;
    size_t count = 0;
    for (const auto& h : data.history) {
        if (count++ >= kMaxHistorySave) break;
        out << "HIST|" << escapeField(h.title) << "|" << escapeField(h.url) << "\n";
    }

    return out.good();
}

} // namespace f2s
