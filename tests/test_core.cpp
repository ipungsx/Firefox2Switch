#include "browser_state.hpp"
#include "html_parser.hpp"
#include "storage.hpp"

#include <cassert>
#include <cstdio>
#include <iostream>

int main() {
    using namespace f2s;

    // 1. HTML entity decoding
    assert(decodeHtmlEntities("AT&amp;T &lt;Switch&gt; &quot;OK&quot; &#39;hi&#39; &#x21;") ==
           "AT&T <Switch> \"OK\" 'hi' !");

    // 2. Relative URL resolution
    assert(resolveUrl("https://en.m.wikipedia.org/wiki/Nintendo_Switch", "/wiki/Firefox") ==
           "https://en.m.wikipedia.org/wiki/Firefox");
    assert(resolveUrl("https://example.com/a/b/page.html", "next.html") ==
           "https://example.com/a/b/next.html");
    assert(resolveUrl("https://example.com/index.html", "//cdn.example.org/app") ==
           "https://cdn.example.org/app");
    assert(resolveUrl("https://example.com/", "javascript:void(0)").empty());
    assert(resolveUrl("https://example.com/", "#section").empty());

    // 3. HTML parsing (script/style stripping, headings, links, paragraphs)
    const std::string sampleHtml = R"(
        <!DOCTYPE html>
        <html>
          <head>
            <title>Firefox &amp; Switch</title>
            <style>body { color: red; }</style>
            <script>console.log("hidden");</script>
          </head>
          <body>
            <h1>Welcome to Firefox2Switch</h1>
            <p>Fast homebrew browsing on Switch.</p>
            <a href="/download">Download Build</a>
            <ul><li>Joy-Con support</li></ul>
          </body>
        </html>
    )";
    ParsedDocument doc = parseHtmlDocument(sampleHtml, "https://firefox2switch.test/home");
    assert(doc.title == "Firefox & Switch");
    assert(doc.linkCount == 1);
    bool foundHeading = false;
    bool foundLink = false;
    for (const auto& b : doc.blocks) {
        if (b.type == BlockType::Heading1 && b.text == "Welcome to Firefox2Switch") foundHeading = true;
        if (b.type == BlockType::Link && b.href == "https://firefox2switch.test/download") foundLink = true;
        assert(b.text.find("console.log") == std::string::npos);
        assert(b.text.find("color: red") == std::string::npos);
    }
    assert(foundHeading);
    assert(foundLink);

    // 4. Address normalization (URL vs Search)
    assert(normalizeAddressInput("mozilla.org", SearchEngine::DuckDuckGo) == "https://mozilla.org");
    assert(normalizeAddressInput("http://68k.news", SearchEngine::DuckDuckGo) == "http://68k.news");
    assert(normalizeAddressInput("nintendo switch homebrew", SearchEngine::DuckDuckGo) ==
           "https://lite.duckduckgo.com/lite/?q=nintendo+switch+homebrew");

    // 5. Storage round-trip
    const std::string tmpPath = "/tmp/f2s_test_storage.dat";
    PersistentData saved;
    saved.settings.darkMode = false;
    saved.settings.bottomToolbar = false;
    saved.settings.searchEngine = SearchEngine::Wikipedia;
    saved.bookmarks.push_back({"Test | Site", "https://example.com"});
    saved.history.push_back({"Home", "https://example.com/home"});
    assert(savePersistentData(tmpPath, saved));

    PersistentData loaded = loadPersistentData(tmpPath);
    assert(loaded.settings.darkMode == false);
    assert(loaded.settings.bottomToolbar == false);
    assert(loaded.settings.searchEngine == SearchEngine::Wikipedia);
    assert(loaded.bookmarks.size() == 1 && loaded.bookmarks[0].title == "Test | Site");
    assert(loaded.history.size() == 1 && loaded.history[0].url == "https://example.com/home");
    std::remove(tmpPath.c_str());

    std::cout << "All Firefox2Switch core tests passed!\n";
    return 0;
}
