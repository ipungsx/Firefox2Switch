#include "browser_state.hpp"
#include "net_client.hpp"
#include "platform.hpp"

#include <algorithm>
#include <cctype>

namespace f2s {

namespace {

constexpr size_t kMaxTabs = 12;

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool looksLikeUrl(const std::string& input) {
    if (input.empty()) return false;
    if (input.find(' ') != std::string::npos) return false;
    if (input.rfind("http://", 0) == 0 ||
        input.rfind("https://", 0) == 0 ||
        input.rfind("about:", 0) == 0) {
        return true;
    }
    size_t dot = input.find('.');
    if (dot != std::string::npos && dot > 0 && dot + 1 < input.size()) {
        return true;
    }
    if (input.rfind("localhost", 0) == 0) {
        return true;
    }
    return false;
}

} // namespace

std::string normalizeAddressInput(const std::string& rawInput, SearchEngine engine) {
    std::string s = trim(rawInput);
    if (s.empty() || s == "about:home") {
        return "about:home";
    }
    if (s.rfind("http://", 0) == 0 || s.rfind("https://", 0) == 0) {
        return s;
    }
    if (looksLikeUrl(s)) {
        return "https://" + s;
    }
    return buildSearchUrl(engine, s);
}

BrowserState::BrowserState(std::string dataPath)
    : dataPath_(std::move(dataPath)) {
    data_ = loadPersistentData(dataPath_);
    newTab("about:home");

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    // 1 MB stack prevents Switch libnx stack overflow during libcurl/SSL + HTML parsing
    pthread_attr_setstacksize(&attr, 1024 * 1024);
    if (pthread_create(&workerThread_, &attr, &BrowserState::workerEntry, this) == 0) {
        workerStarted_ = true;
    }
    pthread_attr_destroy(&attr);
}

BrowserState::~BrowserState() {
    if (workerStarted_) {
        {
            std::lock_guard<std::mutex> lock(jobMutex_);
            stopWorker_ = true;
        }
        jobCv_.notify_all();
        pthread_join(workerThread_, nullptr);
        workerStarted_ = false;
    }
    save();
}

void BrowserState::update() {
    if (statusFrames_ > 0) {
        --statusFrames_;
        if (statusFrames_ == 0) {
            statusMsg_.clear();
        }
    }

    std::vector<PendingResult> ready;
    {
        std::lock_guard<std::mutex> lock(resultMutex_);
        ready.swap(completedResults_);
    }

    for (auto& res : ready) {
        for (auto& tab : tabs_) {
            if (tab.id != res.tabId) continue;
            tab.isLoading = false;
            tab.httpStatus = res.statusCode;

            if (res.ok) {
                tab.url = res.finalUrl;
                tab.title = res.doc.title.empty() ? res.finalUrl : res.doc.title;
                tab.document = std::move(res.doc);
                tab.errorMessage.clear();
                tab.scrollY = 0.0f;
                tab.focusedLinkIdx = -1;
                if (tab.historyIndex >= 0 &&
                    tab.historyIndex < static_cast<int>(tab.historyStack.size())) {
                    tab.historyStack[tab.historyIndex] = tab.url;
                }
                addHistoryEntry(tab.title, tab.url);
            } else {
                tab.errorMessage = res.error.empty() ? "Failed to load page." : res.error;
                tab.title = "Connection Error";
                tab.document = {};
                tab.document.title = tab.title;
                tab.document.blocks.push_back({BlockType::Heading1, "Unable to load page", ""});
                tab.document.blocks.push_back({BlockType::Paragraph, "URL: " + res.finalUrl, ""});
                tab.document.blocks.push_back({BlockType::Paragraph, "Error: " + tab.errorMessage, ""});
                tab.document.blocks.push_back({
                    BlockType::Paragraph,
                    "Tip: Check your Wi-Fi connection, or press Y on Switch to try Nintendo Switch's built-in WebKit Applet.",
                    ""
                });
            }
            break;
        }
    }
}

int BrowserState::newTab(const std::string& initialUrl) {
    if (tabs_.size() >= kMaxTabs) {
        setStatusMessage("Maximum 12 tabs reached.");
        return activeTabIdx_;
    }

    Tab tab;
    tab.id = nextTabId_++;
    tab.url = "about:home";
    tab.title = "New Tab";
    tab.historyStack = {"about:home"};
    tab.historyIndex = 0;

    tabs_.push_back(std::move(tab));
    activeTabIdx_ = static_cast<int>(tabs_.size()) - 1;

    if (!initialUrl.empty() && initialUrl != "about:home") {
        navigateUrl(initialUrl, true);
    }
    return activeTabIdx_;
}

void BrowserState::closeTab(int index) {
    if (index < 0 || index >= static_cast<int>(tabs_.size())) return;
    if (tabs_.size() == 1) {
        goHome();
        return;
    }
    tabs_.erase(tabs_.begin() + index);
    if (activeTabIdx_ >= static_cast<int>(tabs_.size())) {
        activeTabIdx_ = static_cast<int>(tabs_.size()) - 1;
    }
}

void BrowserState::switchTab(int index) {
    if (index >= 0 && index < static_cast<int>(tabs_.size())) {
        activeTabIdx_ = index;
    }
}

void BrowserState::nextTab() {
    if (tabs_.size() <= 1) return;
    activeTabIdx_ = (activeTabIdx_ + 1) % static_cast<int>(tabs_.size());
}

void BrowserState::prevTab() {
    if (tabs_.size() <= 1) return;
    activeTabIdx_ = (activeTabIdx_ + static_cast<int>(tabs_.size()) - 1) % static_cast<int>(tabs_.size());
}

Tab& BrowserState::activeTab() {
    return tabs_[activeTabIdx_];
}

const Tab& BrowserState::activeTab() const {
    return tabs_[activeTabIdx_];
}

void BrowserState::navigateInput(const std::string& rawInput) {
    std::string url = normalizeAddressInput(rawInput, data_.settings.searchEngine);
    navigateUrl(url, true);
}

void BrowserState::navigateUrl(const std::string& url, bool pushHistory) {
    Tab& tab = activeTab();
    tab.scrollY = 0.0f;
    tab.focusedLinkIdx = -1;
    tab.errorMessage.clear();

    if (pushHistory) {
        if (tab.historyIndex + 1 < static_cast<int>(tab.historyStack.size())) {
            tab.historyStack.resize(tab.historyIndex + 1);
        }
        if (tab.historyStack.empty() || tab.historyStack.back() != url) {
            tab.historyStack.push_back(url);
            tab.historyIndex = static_cast<int>(tab.historyStack.size()) - 1;
        }
    }

    tab.url = url;
    if (url == "about:home") {
        tab.title = "New Tab";
        tab.isLoading = false;
        tab.document = {};
        return;
    }

    // On Nintendo Switch with Full WebKit mode enabled, open directly in native WebKit Applet
    // so full JS/video sites like YouTube work out of the box.
    if (platform::isSwitch() && data_.settings.preferWebKit) {
        std::string err;
        if (platform::launchWebApplet(url, err)) {
            tab.title = url;
            tab.isLoading = false;
            tab.document = {};
            tab.document.title = url;
            tab.document.blocks.push_back({BlockType::Heading1, "Opened in Switch WebKit Browser", ""});
            tab.document.blocks.push_back({BlockType::Paragraph, "URL: " + url, ""});
            tab.document.blocks.push_back({
                BlockType::Paragraph,
                "Press Y or Reload to reopen in WebKit, or switch Engine to Built-in Reader in + Menu.",
                ""
            });
            addHistoryEntry(url, url);
            setStatusMessage("Returned from Switch WebKit Applet.", 150);
            return;
        }
        // Fallback cleanly to Built-in Reader if Web Applet isn't available (e.g. Applet Mode)
        setStatusMessage("WebKit unavailable (use Title Override). Using Built-in Reader.", 220);
    }

    tab.title = "Loading...";
    tab.isLoading = true;
    startAsyncFetch(tab.id, url);
}

bool BrowserState::canGoBack() const {
    const Tab& tab = activeTab();
    return tab.historyIndex > 0;
}

bool BrowserState::canGoForward() const {
    const Tab& tab = activeTab();
    return tab.historyIndex + 1 < static_cast<int>(tab.historyStack.size());
}

void BrowserState::goBack() {
    Tab& tab = activeTab();
    if (tab.historyIndex <= 0) return;
    --tab.historyIndex;
    navigateUrl(tab.historyStack[tab.historyIndex], false);
}

void BrowserState::goForward() {
    Tab& tab = activeTab();
    if (tab.historyIndex + 1 >= static_cast<int>(tab.historyStack.size())) return;
    ++tab.historyIndex;
    navigateUrl(tab.historyStack[tab.historyIndex], false);
}

void BrowserState::reload() {
    Tab& tab = activeTab();
    if (tab.url == "about:home") return;
    navigateUrl(tab.url, false);
}

void BrowserState::goHome() {
    navigateUrl("about:home", true);
}

bool BrowserState::isBookmarked(const std::string& url) const {
    for (const auto& bm : data_.bookmarks) {
        if (bm.url == url) return true;
    }
    return false;
}

bool BrowserState::toggleBookmarkCurrent() {
    const Tab& tab = activeTab();
    if (tab.url.empty() || tab.url == "about:home") {
        setStatusMessage("Open a website to bookmark it.");
        return false;
    }

    for (size_t i = 0; i < data_.bookmarks.size(); ++i) {
        if (data_.bookmarks[i].url == tab.url) {
            data_.bookmarks.erase(data_.bookmarks.begin() + i);
            save();
            setStatusMessage("Removed from bookmarks.");
            return false;
        }
    }

    std::string title = tab.title.empty() ? tab.url : tab.title;
    data_.bookmarks.insert(data_.bookmarks.begin(), {title, tab.url});
    save();
    setStatusMessage("Saved to bookmarks!");
    return true;
}

void BrowserState::removeBookmark(size_t idx) {
    if (idx < data_.bookmarks.size()) {
        data_.bookmarks.erase(data_.bookmarks.begin() + idx);
        save();
    }
}

void BrowserState::clearHistory() {
    data_.history.clear();
    save();
    setStatusMessage("Browsing history cleared.");
}

void BrowserState::save() {
    savePersistentData(dataPath_, data_);
}

void BrowserState::setStatusMessage(const std::string& msg, uint32_t frames) {
    statusMsg_ = msg;
    statusFrames_ = frames;
}

std::string BrowserState::statusMessage() const {
    return statusMsg_;
}

void* BrowserState::workerEntry(void* arg) {
    auto* self = static_cast<BrowserState*>(arg);
    if (self) {
        self->workerLoop();
    }
    return nullptr;
}

void BrowserState::workerLoop() {
    while (true) {
        FetchJob job;
        {
            std::unique_lock<std::mutex> lock(jobMutex_);
            jobCv_.wait(lock, [this]() { return stopWorker_ || !jobQueue_.empty(); });
            if (stopWorker_) break;
            job = std::move(jobQueue_.front());
            jobQueue_.pop_front();
        }

        HttpResponse resp = net::fetchUrl(job.url);
        PendingResult res;
        res.tabId = job.tabId;
        res.requestId = job.requestId;
        res.finalUrl = resp.finalUrl.empty() ? job.url : resp.finalUrl;
        res.ok = resp.ok;
        res.statusCode = resp.statusCode;
        res.error = resp.error;
        if (resp.ok) {
            res.doc = parseHtmlDocument(resp.body, res.finalUrl, resp.contentType);
        }

        std::lock_guard<std::mutex> lock(resultMutex_);
        completedResults_.push_back(std::move(res));
    }
}

void BrowserState::startAsyncFetch(int tabId, const std::string& url) {
    uint64_t reqId = nextRequestId_.fetch_add(1);
    if (!workerStarted_) {
        // Fallback: synchronous fetch on main thread if worker failed to spawn
        HttpResponse resp = net::fetchUrl(url);
        PendingResult res;
        res.tabId = tabId;
        res.requestId = reqId;
        res.finalUrl = resp.finalUrl.empty() ? url : resp.finalUrl;
        res.ok = resp.ok;
        res.statusCode = resp.statusCode;
        res.error = resp.error;
        if (resp.ok) {
            res.doc = parseHtmlDocument(resp.body, res.finalUrl, resp.contentType);
        }
        std::lock_guard<std::mutex> lock(resultMutex_);
        completedResults_.push_back(std::move(res));
        return;
    }

    {
        std::lock_guard<std::mutex> lock(jobMutex_);
        jobQueue_.push_back({tabId, reqId, url});
    }
    jobCv_.notify_one();
}

void BrowserState::addHistoryEntry(const std::string& title, const std::string& url) {
    if (url.empty() || url == "about:home") return;
    // Deduplicate most recent entry
    if (!data_.history.empty() && data_.history.front().url == url) {
        data_.history.front().title = title;
        return;
    }
    data_.history.insert(data_.history.begin(), {title, url});
    if (data_.history.size() > 80) {
        data_.history.resize(80);
    }
    save();
}

} // namespace f2s
