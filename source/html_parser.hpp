#pragma once

#include <string>
#include <vector>

namespace f2s {

enum class BlockType {
    Heading1,
    Heading2,
    Heading3,
    Paragraph,
    ListItem,
    Link,
    CodeBlock,
    Quote,
    Divider
};

struct ContentBlock {
    BlockType type = BlockType::Paragraph;
    std::string text;
    std::string href; // Non-empty for clickable Link blocks
};

struct ParsedDocument {
    std::string title;
    std::vector<ContentBlock> blocks;
    int linkCount = 0;
};

// Decode HTML entities (&amp;, &#39;, &#x27;, &nbsp;, etc.) into UTF-8.
std::string decodeHtmlEntities(const std::string& input);

// Resolve a relative or protocol-relative href against a base URL.
// Returns empty string for unsupported schemes like javascript: or mailto:.
std::string resolveUrl(const std::string& baseUrl, const std::string& href);

// URL-encode a query string for search engines.
std::string urlEncode(const std::string& value);

// Parse raw HTML (or plain text) into a clean, Switch-friendly structured document.
ParsedDocument parseHtmlDocument(const std::string& html,
                                 const std::string& baseUrl,
                                 const std::string& contentType = "text/html");

} // namespace f2s
