#include "html_parser.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace f2s {

namespace {

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string trimWhitespace(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string collapseWhitespace(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    bool lastSpace = false;
    for (unsigned char c : s) {
        if (std::isspace(c)) {
            if (!lastSpace) {
                out.push_back(' ');
                lastSpace = true;
            }
        } else {
            out.push_back(static_cast<char>(c));
            lastSpace = false;
        }
    }
    return trimWhitespace(out);
}

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp == 0) return;
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string extractAttribute(const std::string& tagContent, const std::string& attrName) {
    std::string lower = toLowerAscii(tagContent);
    std::string needle = toLowerAscii(attrName);
    size_t pos = 0;

    while ((pos = lower.find(needle, pos)) != std::string::npos) {
        bool boundaryBefore = (pos == 0 || std::isspace(static_cast<unsigned char>(lower[pos - 1])) ||
                               lower[pos - 1] == '/' || lower[pos - 1] == '"' || lower[pos - 1] == '\'');
        size_t after = pos + needle.size();
        if (!boundaryBefore) {
            pos = after;
            continue;
        }
        while (after < lower.size() && std::isspace(static_cast<unsigned char>(lower[after]))) {
            ++after;
        }
        if (after >= lower.size() || lower[after] != '=') {
            pos = after;
            continue;
        }
        ++after;
        while (after < lower.size() && std::isspace(static_cast<unsigned char>(lower[after]))) {
            ++after;
        }
        if (after >= tagContent.size()) return "";

        char quote = tagContent[after];
        if (quote == '"' || quote == '\'') {
            size_t endQuote = tagContent.find(quote, after + 1);
            if (endQuote == std::string::npos) return "";
            return decodeHtmlEntities(tagContent.substr(after + 1, endQuote - after - 1));
        } else {
            size_t endVal = after;
            while (endVal < tagContent.size() &&
                   !std::isspace(static_cast<unsigned char>(tagContent[endVal])) &&
                   tagContent[endVal] != '>') {
                ++endVal;
            }
            return decodeHtmlEntities(tagContent.substr(after, endVal - after));
        }
    }
    return "";
}

} // namespace

std::string decodeHtmlEntities(const std::string& input) {
    std::string out;
    out.reserve(input.size());

    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] != '&') {
            out.push_back(input[i]);
            continue;
        }

        size_t semi = input.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 12) {
            out.push_back('&');
            continue;
        }

        std::string ent = input.substr(i + 1, semi - i - 1);
        if (ent == "amp") { out.push_back('&'); }
        else if (ent == "lt") { out.push_back('<'); }
        else if (ent == "gt") { out.push_back('>'); }
        else if (ent == "quot") { out.push_back('"'); }
        else if (ent == "apos") { out.push_back('\''); }
        else if (ent == "nbsp") { out.push_back(' '); }
        else if (ent == "mdash") { out += "—"; }
        else if (ent == "ndash") { out += "–"; }
        else if (ent == "hellip") { out += "..."; }
        else if (ent == "copy") { out += "(c)"; }
        else if (ent == "bull") { out += "•"; }
        else if (ent == "middot") { out += "·"; }
        else if (ent == "lsquo" || ent == "rsquo") { out.push_back('\''); }
        else if (ent == "ldquo" || ent == "rdquo") { out.push_back('"'); }
        else if (ent.size() >= 2 && ent[0] == '#') {
            uint32_t cp = 0;
            if (ent[1] == 'x' || ent[1] == 'X') {
                cp = static_cast<uint32_t>(std::strtoul(ent.c_str() + 2, nullptr, 16));
            } else {
                cp = static_cast<uint32_t>(std::strtoul(ent.c_str() + 1, nullptr, 10));
            }
            if (cp > 0 && cp <= 0x10FFFF) {
                appendUtf8(out, cp);
            }
        } else {
            out.push_back('&');
            continue;
        }
        i = semi;
    }
    return out;
}

std::string resolveUrl(const std::string& baseUrl, const std::string& rawHref) {
    std::string href = trimWhitespace(rawHref);
    if (href.empty() || href[0] == '#') {
        return "";
    }

    std::string lower = toLowerAscii(href);
    if (lower.rfind("javascript:", 0) == 0 ||
        lower.rfind("mailto:", 0) == 0 ||
        lower.rfind("tel:", 0) == 0 ||
        lower.rfind("data:", 0) == 0) {
        return "";
    }

    if (lower.rfind("http://", 0) == 0 || lower.rfind("https://", 0) == 0) {
        return href;
    }

    // Parse scheme & authority from baseUrl
    size_t schemePos = baseUrl.find("://");
    if (schemePos == std::string::npos) {
        return href;
    }
    std::string scheme = baseUrl.substr(0, schemePos);
    size_t hostStart = schemePos + 3;
    size_t pathStart = baseUrl.find('/', hostStart);
    std::string origin = (pathStart == std::string::npos)
                             ? baseUrl
                             : baseUrl.substr(0, pathStart);

    if (href.rfind("//", 0) == 0) {
        return scheme + ":" + href;
    }

    if (href[0] == '/') {
        return origin + href;
    }

    // Relative path against base directory
    std::string baseNoQuery = baseUrl;
    size_t qPos = baseNoQuery.find_first_of("?#");
    if (qPos != std::string::npos) {
        baseNoQuery = baseNoQuery.substr(0, qPos);
    }

    size_t lastSlash = baseNoQuery.rfind('/');
    if (lastSlash == std::string::npos || lastSlash < hostStart) {
        return origin + "/" + href;
    }

    return baseNoQuery.substr(0, lastSlash + 1) + href;
}

std::string urlEncode(const std::string& value) {
    std::string out;
    out.reserve(value.size() * 2);
    static const char* hex = "0123456789ABCDEF";
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out.push_back('+');
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0x0F]);
        }
    }
    return out;
}

ParsedDocument parseHtmlDocument(const std::string& html,
                                 const std::string& baseUrl,
                                 const std::string& contentType) {
    ParsedDocument doc;
    constexpr size_t kMaxBlocks = 1500;

    std::string lowerCt = toLowerAscii(contentType);
    if (!lowerCt.empty() && lowerCt.find("text/plain") != std::string::npos) {
        doc.title = baseUrl;
        size_t pos = 0;
        while (pos < html.size() && doc.blocks.size() < kMaxBlocks) {
            size_t nl = html.find('\n', pos);
            if (nl == std::string::npos) nl = html.size();
            std::string line = html.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) {
                doc.blocks.push_back({BlockType::CodeBlock, line, ""});
            }
            pos = nl + 1;
        }
        return doc;
    }

    bool inTitle = false;
    bool inPre = false;
    bool inQuote = false;
    bool inLink = false;
    std::string currentLinkHref;
    std::string currentLinkText;

    std::string skipUntilTag;
    BlockType activeBlockType = BlockType::Paragraph;
    std::string buffer;

    auto flushBuffer = [&]() {
        if (doc.blocks.size() >= kMaxBlocks) {
            buffer.clear();
            return;
        }
        std::string text = inPre ? decodeHtmlEntities(buffer)
                                 : collapseWhitespace(decodeHtmlEntities(buffer));
        buffer.clear();
        if (text.empty()) return;

        BlockType type = inPre ? BlockType::CodeBlock
                               : (inQuote ? BlockType::Quote : activeBlockType);
        doc.blocks.push_back({type, text, ""});
    };

    auto flushLink = [&]() {
        if (doc.blocks.size() >= kMaxBlocks) {
            currentLinkText.clear();
            currentLinkHref.clear();
            return;
        }
        std::string text = collapseWhitespace(decodeHtmlEntities(currentLinkText));
        std::string href = resolveUrl(baseUrl, currentLinkHref);
        currentLinkText.clear();
        currentLinkHref.clear();

        if (!text.empty() && !href.empty()) {
            doc.blocks.push_back({BlockType::Link, text, href});
            ++doc.linkCount;
        } else if (!text.empty()) {
            if (!buffer.empty()) buffer.push_back(' ');
            buffer += text;
        }
    };

    const size_t n = html.size();
    size_t i = 0;

    while (i < n && doc.blocks.size() < kMaxBlocks) {
        if (html[i] == '<') {
            // HTML comment <!-- ... -->
            if (i + 3 < n && html[i + 1] == '!' && html[i + 2] == '-' && html[i + 3] == '-') {
                size_t endComment = html.find("-->", i + 4);
                i = (endComment == std::string::npos) ? n : endComment + 3;
                continue;
            }

            size_t closeGt = html.find('>', i + 1);
            if (closeGt == std::string::npos) {
                break;
            }

            std::string rawTag = html.substr(i + 1, closeGt - i - 1);
            i = closeGt + 1;

            std::string trimmed = trimWhitespace(rawTag);
            if (trimmed.empty() || trimmed[0] == '!' || trimmed[0] == '?') {
                continue;
            }

            bool isClosing = (trimmed[0] == '/');
            size_t nameStart = isClosing ? 1 : 0;
            size_t nameEnd = nameStart;
            while (nameEnd < trimmed.size() &&
                   !std::isspace(static_cast<unsigned char>(trimmed[nameEnd])) &&
                   trimmed[nameEnd] != '/') {
                ++nameEnd;
            }
            std::string tag = toLowerAscii(trimmed.substr(nameStart, nameEnd - nameStart));

            // If inside ignored tags (<script>, <style>, <noscript>, <svg>, <template>)
            if (!skipUntilTag.empty()) {
                if (isClosing && tag == skipUntilTag) {
                    skipUntilTag.clear();
                }
                continue;
            }

            if (!isClosing &&
                (tag == "script" || tag == "style" || tag == "noscript" ||
                 tag == "svg" || tag == "template")) {
                // Only enter skip mode if not self-closing
                if (trimmed.back() != '/') {
                    skipUntilTag = tag;
                }
                continue;
            }

            if (tag == "title") {
                inTitle = !isClosing;
                continue;
            }

            if (tag == "a") {
                if (!isClosing) {
                    flushBuffer();
                    inLink = true;
                    currentLinkHref = extractAttribute(trimmed, "href");
                    currentLinkText.clear();
                } else if (inLink) {
                    flushLink();
                    inLink = false;
                }
                continue;
            }

            if (tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" || tag == "h5" || tag == "h6") {
                flushBuffer();
                if (!isClosing) {
                    if (tag == "h1") activeBlockType = BlockType::Heading1;
                    else if (tag == "h2") activeBlockType = BlockType::Heading2;
                    else activeBlockType = BlockType::Heading3;
                } else {
                    activeBlockType = BlockType::Paragraph;
                }
                continue;
            }

            if (tag == "li") {
                flushBuffer();
                activeBlockType = isClosing ? BlockType::Paragraph : BlockType::ListItem;
                continue;
            }

            if (tag == "pre") {
                flushBuffer();
                inPre = !isClosing;
                continue;
            }

            if (tag == "blockquote") {
                flushBuffer();
                inQuote = !isClosing;
                continue;
            }

            if (tag == "hr") {
                flushBuffer();
                if (doc.blocks.size() < kMaxBlocks) {
                    doc.blocks.push_back({BlockType::Divider, "", ""});
                }
                continue;
            }

            if (tag == "p" || tag == "div" || tag == "section" || tag == "article" ||
                tag == "header" || tag == "footer" || tag == "main" || tag == "nav" ||
                tag == "tr" || tag == "br" || tag == "ul" || tag == "ol" || tag == "dd" || tag == "dt") {
                flushBuffer();
                if (isClosing && activeBlockType != BlockType::Paragraph) {
                    activeBlockType = BlockType::Paragraph;
                }
                continue;
            }

            // Inline image alt text
            if (!isClosing && tag == "img") {
                std::string alt = trimWhitespace(extractAttribute(trimmed, "alt"));
                if (!alt.empty()) {
                    if (inLink) {
                        if (!currentLinkText.empty()) currentLinkText.push_back(' ');
                        currentLinkText += alt;
                    } else {
                        if (!buffer.empty()) buffer.push_back(' ');
                        buffer += "[Image: " + alt + "]";
                    }
                }
            }
        } else {
            size_t nextLt = html.find('<', i);
            if (nextLt == std::string::npos) nextLt = n;
            std::string chunk = html.substr(i, nextLt - i);
            i = nextLt;

            if (!skipUntilTag.empty()) {
                continue;
            }

            if (inTitle) {
                doc.title += chunk;
            } else if (inLink) {
                currentLinkText += chunk;
            } else {
                buffer += chunk;
            }
        }
    }

    if (inLink) {
        flushLink();
    }
    flushBuffer();

    doc.title = collapseWhitespace(decodeHtmlEntities(doc.title));
    if (doc.title.empty()) {
        doc.title = baseUrl;
    }

    if (doc.blocks.empty()) {
        doc.blocks.push_back({
            BlockType::Paragraph,
            "No readable HTML content was found on this page. Press Y on Nintendo Switch to open it in Full WebKit Mode.",
            ""
        });
    }

    return doc;
}

} // namespace f2s
