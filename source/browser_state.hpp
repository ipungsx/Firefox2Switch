#pragma once

#include "html_parser.hpp"
#include "storage.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <pthread.h>
#include <string>
#include <vector>

namespace f2s {

struct Tab {
    int id = 0;
    std::string url = "about:home";
    std::string title = "New Tab";
    std::vector<std::string> historyStack = {"about:home"};
    int historyIndex = 0;

    ParsedDocument document;
    bool isLoading = false;
    std::string errorMessage;
    long httpStatus = 0;

    // UI viewport state per tab
    float scrollY = 0.0f;
    int focusedLinkIdx = -1; // Index into clickable links on page
};

// Normalize user input from the address/search bar into a valid URL or search query URL.
std::string normalizeAddressInput(const std::string& rawInput, SearchEngine engine);

class BrowserState {
public:
    explicit BrowserState(std::string dataPath);
    ~BrowserState();

    // Poll background fetch completions; call once per frame on UI thread.
    void update();

    // Tab management
    int newTab(const std::string& initialUrl = "about:home");
    void closeTab(int index);
    void switchTab(int index);
    void nextTab();
    void prevTab();

    Tab& activeTab();
    const Tab& activeTab() const;
    int activeTabIndex() const { return activeTabIdx_; }
    const std::vector<Tab>& tabs() const { return tabs_; }

    // Navigation
    void navigateInput(const std::string& rawInput);
    void navigateUrl(const std::string& url, bool pushHistory = true);
    bool canGoBack() const;
    bool canGoForward() const;
    void goBack();
    void goForward();
    void reload();
    void goHome();

    // Bookmarks & History
    bool isBookmarked(const std::string& url) const;
    bool toggleBookmarkCurrent();
    void removeBookmark(size_t idx);
    void clearHistory();

    // Settings
    BrowserSettings& settings() { return data_.settings; }
    const BrowserSettings& settings() const { return data_.settings; }
    const std::vector<Bookmark>& bookmarks() const { return data_.bookmarks; }
    const std::vector<HistoryEntry>& history() const { return data_.history; }
    void save();

    // Toast notification helper
    void setStatusMessage(const std::string& msg, uint32_t frames = 180);
    std::string statusMessage() const;

private:
    struct FetchJob {
        int tabId = -1;
        uint64_t requestId = 0;
        std::string url;
    };

    struct PendingResult {
        int tabId = -1;
        uint64_t requestId = 0;
        std::string finalUrl;
        bool ok = false;
        long statusCode = 0;
        std::string error;
        ParsedDocument doc;
    };

    static void* workerEntry(void* arg);
    void workerLoop();
    void startAsyncFetch(int tabId, const std::string& url);
    void addHistoryEntry(const std::string& title, const std::string& url);

    std::string dataPath_;
    PersistentData data_;
    std::vector<Tab> tabs_;
    int activeTabIdx_ = 0;
    int nextTabId_ = 1;
    std::atomic<uint64_t> nextRequestId_{1};

    // Dedicated network worker thread with 1 MB stack (prevents Switch libnx stack overflow)
    pthread_t workerThread_{};
    bool workerStarted_ = false;
    bool stopWorker_ = false;
    std::mutex jobMutex_;
    std::condition_variable jobCv_;
    std::deque<FetchJob> jobQueue_;

    std::mutex resultMutex_;
    std::vector<PendingResult> completedResults_;

    std::string statusMsg_;
    uint32_t statusFrames_ = 0;
};

} // namespace f2s
