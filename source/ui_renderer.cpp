#include "ui_renderer.hpp"
#include "platform.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace f2s {

namespace {

constexpr int kPadA = 0;
constexpr int kPadB = 1;
constexpr int kPadX = 2;
constexpr int kPadY = 3;
constexpr int kPadL = 6;
constexpr int kPadR = 7;
constexpr int kPadZL = 8;
constexpr int kPadZR = 9;
constexpr int kPadPlus = 10;
constexpr int kPadMinus = 11;
constexpr int kPadLeft = 12;
constexpr int kPadUp = 13;
constexpr int kPadRight = 14;
constexpr int kPadDown = 15;

constexpr int kMenuItemCount = 10;

} // namespace

UiApp::UiApp(BrowserState& state) : state_(state) {}

UiApp::~UiApp() {
    if (fontTitle_) TTF_CloseFont(fontTitle_);
    if (fontHeading_) TTF_CloseFont(fontHeading_);
    if (fontBody_) TTF_CloseFont(fontBody_);
    if (fontSmall_) TTF_CloseFont(fontSmall_);
    if (fontMono_) TTF_CloseFont(fontMono_);
    if (joystick_) SDL_JoystickClose(joystick_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    TTF_Quit();
    SDL_Quit();
}

bool UiApp::init() {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) < 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }

    if (TTF_Init() < 0) {
        std::fprintf(stderr, "TTF_Init failed: %s\n", TTF_GetError());
        return false;
    }

    Uint32 winFlags = SDL_WINDOW_SHOWN;
#ifdef __SWITCH__
    winFlags |= SDL_WINDOW_FULLSCREEN;
#endif

    window_ = SDL_CreateWindow(
        "Firefox2Switch",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        kScreenWidth,
        kScreenHeight,
        winFlags);
    if (!window_) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return false;
    }

    renderer_ = SDL_CreateRenderer(
        window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer_) {
        std::fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return false;
    }

    SDL_RenderSetLogicalSize(renderer_, kScreenWidth, kScreenHeight);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);

    SDL_JoystickEventState(SDL_ENABLE);
    if (SDL_NumJoysticks() > 0) {
        joystick_ = SDL_JoystickOpen(0);
    }

    std::string base = platform::fontBasePath();
    std::string regPath = base + "DejaVuSans.ttf";
    std::string boldPath = base + "DejaVuSans-Bold.ttf";
    std::string monoPath = base + "DejaVuSansMono.ttf";

    fontTitle_ = TTF_OpenFont(boldPath.c_str(), 28);
    fontHeading_ = TTF_OpenFont(boldPath.c_str(), 21);
    fontBody_ = TTF_OpenFont(regPath.c_str(), 18);
    fontSmall_ = TTF_OpenFont(regPath.c_str(), 14);
    fontMono_ = TTF_OpenFont(monoPath.c_str(), 15);

    if (!fontTitle_ || !fontHeading_ || !fontBody_ || !fontSmall_ || !fontMono_) {
        std::fprintf(stderr, "TTF_OpenFont failed: %s\n", TTF_GetError());
        return false;
    }

    return true;
}

void UiApp::run() {
#ifdef __SWITCH__
    while (running_ && appletMainLoop()) {
#else
    while (running_) {
#endif
        handleEvents();
        state_.update();

        // Analog stick smooth scrolling when browsing a web page
        if (joystick_ && overlay_ == OverlayMode::None && state_.activeTab().url != "about:home") {
            Sint16 ly = SDL_JoystickGetAxis(joystick_, 1);
            Sint16 ry = SDL_JoystickGetAxis(joystick_, 3);
            float delta = 0.0f;
            if (std::abs(ly) > 7000) {
                delta += (static_cast<float>(ly) / 32767.0f) * 14.0f;
            }
            if (std::abs(ry) > 7000) {
                delta += (static_cast<float>(ry) / 32767.0f) * 28.0f;
            }
            if (delta != 0.0f) {
                Tab& tab = state_.activeTab();
                tab.scrollY = std::clamp(tab.scrollY + delta, 0.0f, maxScrollY_);
            }
        }

        render();
        ++frameCount_;
        SDL_Delay(16);
    }
}

void UiApp::openUrlPrompt() {
    std::string initial = (state_.activeTab().url == "about:home") ? "" : state_.activeTab().url;
    std::string result;
    if (platform::showNativeKeyboard("Firefox2Switch", "Enter URL or search query", initial, result)) {
        if (!result.empty()) {
            overlay_ = OverlayMode::None;
            state_.navigateInput(result);
        }
        return;
    }

    // Desktop fallback text input overlay
    inputBuffer_ = initial;
    overlay_ = OverlayMode::UrlInput;
    SDL_StartTextInput();
}

void UiApp::openInWebApplet() {
    std::string err;
    std::string url = state_.activeTab().url;
    if (!platform::launchWebApplet(url, err)) {
        state_.setStatusMessage(err, 240);
    } else {
        state_.setStatusMessage("Returned from Switch WebKit Applet.", 150);
    }
}

void UiApp::handleEvents() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) {
            running_ = false;
            return;
        }

        if (overlay_ == OverlayMode::UrlInput) {
            if (e.type == SDL_TEXTINPUT) {
                if (inputBuffer_.size() < 256) {
                    inputBuffer_ += e.text.text;
                }
            } else if (e.type == SDL_KEYDOWN) {
                if (e.key.keysym.sym == SDLK_RETURN) {
                    SDL_StopTextInput();
                    overlay_ = OverlayMode::None;
                    if (!inputBuffer_.empty()) {
                        state_.navigateInput(inputBuffer_);
                    }
                } else if (e.key.keysym.sym == SDLK_ESCAPE) {
                    SDL_StopTextInput();
                    overlay_ = OverlayMode::None;
                } else if (e.key.keysym.sym == SDLK_BACKSPACE && !inputBuffer_.empty()) {
                    inputBuffer_.pop_back();
                }
            } else if (e.type == SDL_MOUSEBUTTONDOWN) {
                handleTouchOrClick(e.button.x, e.button.y);
            }
            continue;
        }

        if (e.type == SDL_JOYBUTTONDOWN) {
            switch (e.jbutton.button) {
                case kPadA:     handleActionConfirm(); break;
                case kPadB:     handleActionBack(); break;
                case kPadX:
                    if (overlay_ == OverlayMode::Bookmarks && !state_.bookmarks().empty()) {
                        state_.removeBookmark(static_cast<size_t>(listFocusIdx_));
                        if (listFocusIdx_ >= static_cast<int>(state_.bookmarks().size())) {
                            listFocusIdx_ = std::max(0, static_cast<int>(state_.bookmarks().size()) - 1);
                        }
                    } else if (overlay_ == OverlayMode::History) {
                        state_.clearHistory();
                        listFocusIdx_ = 0;
                    } else {
                        openUrlPrompt();
                    }
                    break;
                case kPadY:
                    if (overlay_ == OverlayMode::TabTray) {
                        state_.newTab("about:home");
                        overlay_ = OverlayMode::None;
                    } else {
                        openInWebApplet();
                    }
                    break;
                case kPadL:
                    if (overlay_ == OverlayMode::None) state_.prevTab();
                    break;
                case kPadR:
                    if (overlay_ == OverlayMode::None) state_.nextTab();
                    break;
                case kPadZL:
                    if (overlay_ == OverlayMode::None) state_.goBack();
                    break;
                case kPadZR:
                    if (overlay_ == OverlayMode::None) state_.goForward();
                    break;
                case kPadPlus:
                    if (overlay_ == OverlayMode::Menu) {
                        overlay_ = OverlayMode::None;
                    } else {
                        overlay_ = OverlayMode::Menu;
                        menuFocusIdx_ = 0;
                    }
                    break;
                case kPadMinus:
                    state_.toggleBookmarkCurrent();
                    break;
                case kPadUp:    handleActionUp(); break;
                case kPadDown:  handleActionDown(); break;
                case kPadLeft:  handleActionLeft(); break;
                case kPadRight: handleActionRight(); break;
                default: break;
            }
        } else if (e.type == SDL_KEYDOWN) {
            switch (e.key.keysym.sym) {
                case SDLK_RETURN:    handleActionConfirm(); break;
                case SDLK_ESCAPE:
                case SDLK_BACKSPACE: handleActionBack(); break;
                case SDLK_UP:        handleActionUp(); break;
                case SDLK_DOWN:      handleActionDown(); break;
                case SDLK_LEFT:      handleActionLeft(); break;
                case SDLK_RIGHT:     handleActionRight(); break;
                case SDLK_l:
                case SDLK_x:         openUrlPrompt(); break;
                case SDLK_y:         openInWebApplet(); break;
                case SDLK_t:
                    overlay_ = (overlay_ == OverlayMode::TabTray) ? OverlayMode::None : OverlayMode::TabTray;
                    tabTrayFocusIdx_ = state_.activeTabIndex();
                    break;
                case SDLK_m:
                    overlay_ = (overlay_ == OverlayMode::Menu) ? OverlayMode::None : OverlayMode::Menu;
                    menuFocusIdx_ = 0;
                    break;
                case SDLK_b:
                    state_.toggleBookmarkCurrent();
                    break;
                case SDLK_r:
                    state_.reload();
                    break;
                case SDLK_q:
                    running_ = false;
                    break;
                default: break;
            }
        } else if (e.type == SDL_MOUSEWHEEL) {
            if (overlay_ == OverlayMode::None && state_.activeTab().url != "about:home") {
                Tab& tab = state_.activeTab();
                tab.scrollY = std::clamp(tab.scrollY - e.wheel.y * 55.0f, 0.0f, maxScrollY_);
            }
        } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
            handleTouchOrClick(e.button.x, e.button.y);
        } else if (e.type == SDL_FINGERDOWN) {
            int tx = static_cast<int>(e.tfinger.x * kScreenWidth);
            int ty = static_cast<int>(e.tfinger.y * kScreenHeight);
            touchDragging_ = true;
            touchStartY_ = ty;
            touchLastY_ = ty;
            touchMoved_ = false;
            (void)tx;
        } else if (e.type == SDL_FINGERMOTION && touchDragging_) {
            int ty = static_cast<int>(e.tfinger.y * kScreenHeight);
            int dy = touchLastY_ - ty;
            if (std::abs(ty - touchStartY_) > 12) {
                touchMoved_ = true;
            }
            if (touchMoved_ && overlay_ == OverlayMode::None && state_.activeTab().url != "about:home") {
                Tab& tab = state_.activeTab();
                tab.scrollY = std::clamp(tab.scrollY + static_cast<float>(dy), 0.0f, maxScrollY_);
            }
            touchLastY_ = ty;
        } else if (e.type == SDL_FINGERUP) {
            int tx = static_cast<int>(e.tfinger.x * kScreenWidth);
            int ty = static_cast<int>(e.tfinger.y * kScreenHeight);
            if (!touchMoved_) {
                handleTouchOrClick(tx, ty);
            }
            touchDragging_ = false;
            touchMoved_ = false;
        }
    }
}

void UiApp::handleTouchOrClick(int x, int y) {
    // Iterate in reverse so top-most overlay hit regions win
    for (auto it = hitRegions_.rbegin(); it != hitRegions_.rend(); ++it) {
        const SDL_Rect& r = it->rect;
        if (x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) {
            if (it->onClick) {
                it->onClick();
            }
            return;
        }
    }
}

void UiApp::handleActionConfirm() {
    if (overlay_ == OverlayMode::None) {
        Tab& tab = state_.activeTab();
        if (tab.url == "about:home") {
            if (homeFocusIdx_ == 0) {
                openUrlPrompt();
            } else {
                size_t bmIdx = static_cast<size_t>(homeFocusIdx_ - 1);
                if (bmIdx < state_.bookmarks().size()) {
                    state_.navigateUrl(state_.bookmarks()[bmIdx].url);
                }
            }
        } else if (tab.focusedLinkIdx >= 0 &&
                   tab.focusedLinkIdx < static_cast<int>(currentPageLinks_.size())) {
            state_.navigateUrl(currentPageLinks_[tab.focusedLinkIdx]);
        }
        return;
    }

    if (overlay_ == OverlayMode::TabTray) {
        if (tabTrayFocusIdx_ == static_cast<int>(state_.tabs().size())) {
            state_.newTab("about:home");
        } else {
            state_.switchTab(tabTrayFocusIdx_);
        }
        overlay_ = OverlayMode::None;
        return;
    }

    if (overlay_ == OverlayMode::Bookmarks) {
        if (listFocusIdx_ >= 0 && listFocusIdx_ < static_cast<int>(state_.bookmarks().size())) {
            state_.navigateUrl(state_.bookmarks()[listFocusIdx_].url);
            overlay_ = OverlayMode::None;
        }
        return;
    }

    if (overlay_ == OverlayMode::History) {
        if (listFocusIdx_ >= 0 && listFocusIdx_ < static_cast<int>(state_.history().size())) {
            state_.navigateUrl(state_.history()[listFocusIdx_].url);
            overlay_ = OverlayMode::None;
        }
        return;
    }

    if (overlay_ == OverlayMode::Menu) {
        switch (menuFocusIdx_) {
            case 0: // New Tab
                state_.newTab("about:home");
                overlay_ = OverlayMode::None;
                break;
            case 1: // Bookmarks
                overlay_ = OverlayMode::Bookmarks;
                listFocusIdx_ = 0;
                break;
            case 2: // History
                overlay_ = OverlayMode::History;
                listFocusIdx_ = 0;
                break;
            case 3: // Toggle Bookmark
                state_.toggleBookmarkCurrent();
                overlay_ = OverlayMode::None;
                break;
            case 4: // Open in Switch WebKit Applet
                overlay_ = OverlayMode::None;
                openInWebApplet();
                break;
            case 5: // Toggle Theme
                state_.settings().darkMode = !state_.settings().darkMode;
                state_.save();
                state_.setStatusMessage(state_.settings().darkMode ? "Switched to Dark Theme" : "Switched to Light Theme");
                break;
            case 6: // Toggle Toolbar Position
                state_.settings().bottomToolbar = !state_.settings().bottomToolbar;
                state_.save();
                state_.setStatusMessage(state_.settings().bottomToolbar ? "Toolbar: Bottom (Firefox Android)" : "Toolbar: Top");
                break;
            case 7: // Cycle Search Engine
            {
                int next = (static_cast<int>(state_.settings().searchEngine) + 1) % 4;
                state_.settings().searchEngine = static_cast<SearchEngine>(next);
                state_.save();
                state_.setStatusMessage(std::string("Search Engine: ") + searchEngineName(state_.settings().searchEngine));
                break;
            }
            case 8: // Toggle Browsing Engine (Switch WebKit vs Built-in Reader)
                state_.settings().preferWebKit = !state_.settings().preferWebKit;
                state_.save();
                state_.setStatusMessage(state_.settings().preferWebKit
                                            ? "Engine: Switch WebKit (Full Web / YouTube)"
                                            : "Engine: Built-in Native Reader");
                break;
            case 9: // Exit
                running_ = false;
                break;
            default: break;
        }
    }
}

void UiApp::handleActionBack() {
    if (overlay_ != OverlayMode::None) {
        overlay_ = OverlayMode::None;
        return;
    }
    if (state_.canGoBack()) {
        state_.goBack();
    } else if (state_.activeTab().url != "about:home") {
        state_.goHome();
    }
}

void UiApp::handleActionUp() {
    if (overlay_ == OverlayMode::Menu) {
        menuFocusIdx_ = (menuFocusIdx_ + kMenuItemCount - 1) % kMenuItemCount;
        return;
    }
    if (overlay_ == OverlayMode::Bookmarks) {
        int n = static_cast<int>(state_.bookmarks().size());
        if (n > 0) listFocusIdx_ = (listFocusIdx_ + n - 1) % n;
        return;
    }
    if (overlay_ == OverlayMode::History) {
        int n = static_cast<int>(state_.history().size());
        if (n > 0) listFocusIdx_ = (listFocusIdx_ + n - 1) % n;
        return;
    }
    if (overlay_ == OverlayMode::TabTray) {
        int n = static_cast<int>(state_.tabs().size()) + 1;
        tabTrayFocusIdx_ = (tabTrayFocusIdx_ + n - 1) % n;
        return;
    }

    Tab& tab = state_.activeTab();
    if (tab.url == "about:home") {
        if (homeFocusIdx_ >= 5) homeFocusIdx_ -= 4;
        else homeFocusIdx_ = 0;
    } else if (!currentPageLinks_.empty()) {
        if (tab.focusedLinkIdx <= 0) {
            tab.focusedLinkIdx = 0;
            tab.scrollY = std::max(0.0f, tab.scrollY - 90.0f);
        } else {
            --tab.focusedLinkIdx;
            if (tab.focusedLinkIdx < static_cast<int>(currentPageLinkYs_.size())) {
                float targetY = std::max(0.0f, currentPageLinkYs_[tab.focusedLinkIdx] - 200.0f);
                tab.scrollY = std::clamp(targetY, 0.0f, maxScrollY_);
            }
        }
    } else {
        tab.scrollY = std::max(0.0f, tab.scrollY - 90.0f);
    }
}

void UiApp::handleActionDown() {
    if (overlay_ == OverlayMode::Menu) {
        menuFocusIdx_ = (menuFocusIdx_ + 1) % kMenuItemCount;
        return;
    }
    if (overlay_ == OverlayMode::Bookmarks) {
        int n = static_cast<int>(state_.bookmarks().size());
        if (n > 0) listFocusIdx_ = (listFocusIdx_ + 1) % n;
        return;
    }
    if (overlay_ == OverlayMode::History) {
        int n = static_cast<int>(state_.history().size());
        if (n > 0) listFocusIdx_ = (listFocusIdx_ + 1) % n;
        return;
    }
    if (overlay_ == OverlayMode::TabTray) {
        int n = static_cast<int>(state_.tabs().size()) + 1;
        tabTrayFocusIdx_ = (tabTrayFocusIdx_ + 1) % n;
        return;
    }

    Tab& tab = state_.activeTab();
    if (tab.url == "about:home") {
        int maxHome = std::min(static_cast<int>(state_.bookmarks().size()), 8);
        if (homeFocusIdx_ == 0 && maxHome > 0) homeFocusIdx_ = 1;
        else if (homeFocusIdx_ + 4 <= maxHome) homeFocusIdx_ += 4;
    } else if (!currentPageLinks_.empty()) {
        if (tab.focusedLinkIdx + 1 < static_cast<int>(currentPageLinks_.size())) {
            ++tab.focusedLinkIdx;
            if (tab.focusedLinkIdx < static_cast<int>(currentPageLinkYs_.size())) {
                float targetY = std::max(0.0f, currentPageLinkYs_[tab.focusedLinkIdx] - 200.0f);
                tab.scrollY = std::clamp(targetY, 0.0f, maxScrollY_);
            }
        } else {
            tab.scrollY = std::min(maxScrollY_, tab.scrollY + 90.0f);
        }
    } else {
        tab.scrollY = std::min(maxScrollY_, tab.scrollY + 90.0f);
    }
}

void UiApp::handleActionLeft() {
    if (overlay_ == OverlayMode::TabTray) {
        int n = static_cast<int>(state_.tabs().size()) + 1;
        tabTrayFocusIdx_ = (tabTrayFocusIdx_ + n - 1) % n;
        return;
    }
    if (overlay_ == OverlayMode::None && state_.activeTab().url == "about:home") {
        if (homeFocusIdx_ > 1) --homeFocusIdx_;
    }
}

void UiApp::handleActionRight() {
    if (overlay_ == OverlayMode::TabTray) {
        int n = static_cast<int>(state_.tabs().size()) + 1;
        tabTrayFocusIdx_ = (tabTrayFocusIdx_ + 1) % n;
        return;
    }
    if (overlay_ == OverlayMode::None && state_.activeTab().url == "about:home") {
        int maxHome = std::min(static_cast<int>(state_.bookmarks().size()), 8);
        if (homeFocusIdx_ == 0 && maxHome > 0) homeFocusIdx_ = 1;
        else if (homeFocusIdx_ < maxHome) ++homeFocusIdx_;
    }
}

void UiApp::render() {
    hitRegions_.clear();
    const Theme& t = state_.settings().darkMode ? kDarkTheme : kLightTheme;

    setColor(t.bg);
    SDL_RenderClear(renderer_);

    renderStatusBar(t);

    bool bottomBar = state_.settings().bottomToolbar;
    int toolbarY = bottomBar ? (kScreenHeight - kToolbarHeight) : kStatusBarHeight;
    SDL_Rect viewport;
    viewport.x = 0;
    viewport.w = kScreenWidth;
    viewport.y = bottomBar ? kStatusBarHeight : (kStatusBarHeight + kToolbarHeight);
    viewport.h = kScreenHeight - kStatusBarHeight - kToolbarHeight;

    if (state_.activeTab().url == "about:home") {
        renderHomePage(t, viewport);
    } else {
        renderWebPage(t, viewport);
    }

    renderToolbar(t, toolbarY);

    switch (overlay_) {
        case OverlayMode::TabTray:   renderTabTray(t); break;
        case OverlayMode::Menu:      renderMenuDrawer(t); break;
        case OverlayMode::Bookmarks: renderBookmarksModal(t); break;
        case OverlayMode::History:   renderHistoryModal(t); break;
        case OverlayMode::UrlInput:  renderUrlInputModal(t); break;
        case OverlayMode::None:      break;
    }

    renderToast(t);
    SDL_RenderPresent(renderer_);
}

void UiApp::renderStatusBar(const Theme& t) {
    fillRect(0, 0, kScreenWidth, kStatusBarHeight, t.surface);
    fillRect(0, kStatusBarHeight - 1, kScreenWidth, 1, t.border);

    // Brand pill
    fillRoundedRect(14, 6, 16, 20, 4, t.accent);
    drawText(fontSmall_, "Firefox2Switch", 38, 7, t.textPrimary);

    // Active tab title in center
    std::string tabInfo = "[" + std::to_string(state_.activeTabIndex() + 1) + "/" +
                          std::to_string(state_.tabs().size()) + "] " + state_.activeTab().title;
    drawText(fontSmall_, truncateText(fontSmall_, tabInfo, 520), 210, 7, t.textSecondary);

    // Joy-Con quick control hints on right
    const char* hints = "[A] Open  [B] Back  [X] URL  [Y] WebKit  [L/R] Tabs  [+] Menu";
    drawText(fontSmall_, hints, 765, 7, t.textSecondary);
}

void UiApp::renderToolbar(const Theme& t, int y) {
    fillRect(0, y, kScreenWidth, kToolbarHeight, t.surface);
    fillRect(0, state_.settings().bottomToolbar ? y : (y + kToolbarHeight - 1),
             kScreenWidth, 1, t.border);

    const Tab& tab = state_.activeTab();

    // Animated Firefox loading progress bar
    if (tab.isLoading) {
        int barW = 260;
        int barX = static_cast<int>((frameCount_ * 14) % (kScreenWidth + barW)) - barW;
        fillRect(std::max(0, barX), y, barW, 4, t.accent);
        fillRect(std::max(0, barX + barW / 2), y, barW / 2, 4, t.accentPurple);
    }

    int btnY = y + 12;
    int btnH = 44;

    // Back button
    Color backCol = state_.canGoBack() ? t.textPrimary : t.border;
    fillRoundedRect(16, btnY, 48, btnH, 10, t.surfaceElevated);
    drawText(fontHeading_, "<", 33, btnY + 9, backCol);
    addHitRegion(16, btnY, 48, btnH, [this]() { state_.goBack(); });

    // Forward button
    Color fwdCol = state_.canGoForward() ? t.textPrimary : t.border;
    fillRoundedRect(72, btnY, 48, btnH, 10, t.surfaceElevated);
    drawText(fontHeading_, ">", 89, btnY + 9, fwdCol);
    addHitRegion(72, btnY, 48, btnH, [this]() { state_.goForward(); });

    // Home button
    fillRoundedRect(128, btnY, 54, btnH, 10, t.surfaceElevated);
    drawText(fontSmall_, "Home", 135, btnY + 13, t.textPrimary);
    addHitRegion(128, btnY, 54, btnH, [this]() { state_.goHome(); });

    // Address / Search pill (Firefox Fenix style)
    int pillX = 194;
    int pillW = 720;
    fillRoundedRect(pillX, btnY, pillW, btnH, 22, t.surfaceElevated);
    drawRect(pillX, btnY, pillW, btnH, t.border);

    bool isHttps = (tab.url.rfind("https://", 0) == 0);
    if (tab.url == "about:home") {
        std::string placeholder = std::string("Search with ") +
                                  searchEngineName(state_.settings().searchEngine) +
                                  " or enter address (Press X)";
        drawText(fontBody_, placeholder, pillX + 20, btnY + 11, t.textSecondary);
    } else {
        drawText(fontSmall_, isHttps ? "HTTPS" : "HTTP", pillX + 16, btnY + 13,
                 isHttps ? t.success : t.accent);
        drawText(fontBody_, truncateText(fontBody_, tab.url, pillW - 95),
                 pillX + 78, btnY + 11, t.textPrimary);
    }
    addHitRegion(pillX, btnY, pillW, btnH, [this]() { openUrlPrompt(); });

    // Reload button
    fillRoundedRect(926, btnY, 58, btnH, 10, t.surfaceElevated);
    drawText(fontSmall_, tab.isLoading ? "..." : "Reload", 932, btnY + 13, t.textPrimary);
    addHitRegion(926, btnY, 58, btnH, [this]() { state_.reload(); });

    // WebKit Full Mode button (Y)
    fillRoundedRect(994, btnY, 102, btnH, 10, t.accentPurple);
    drawText(fontSmall_, "Y: WebKit", 1010, btnY + 13, {255, 255, 255, 255});
    addHitRegion(994, btnY, 102, btnH, [this]() { openInWebApplet(); });

    // Tab counter badge
    fillRoundedRect(1106, btnY, 64, btnH, 10, t.badgeBg);
    drawRect(1118, btnY + 9, 40, 26, t.textPrimary);
    drawText(fontSmall_, std::to_string(state_.tabs().size()), 1133, btnY + 13, t.textPrimary);
    addHitRegion(1106, btnY, 64, btnH, [this]() {
        overlay_ = (overlay_ == OverlayMode::TabTray) ? OverlayMode::None : OverlayMode::TabTray;
        tabTrayFocusIdx_ = state_.activeTabIndex();
    });

    // Menu button (+)
    fillRoundedRect(1180, btnY, 84, btnH, 10, t.surfaceElevated);
    drawText(fontSmall_, "+ Menu", 1196, btnY + 13, t.textPrimary);
    addHitRegion(1180, btnY, 84, btnH, [this]() {
        overlay_ = (overlay_ == OverlayMode::Menu) ? OverlayMode::None : OverlayMode::Menu;
        menuFocusIdx_ = 0;
    });
}

void UiApp::renderHomePage(const Theme& t, const SDL_Rect& vp) {
    currentPageLinks_.clear();
    currentPageLinkYs_.clear();
    maxScrollY_ = 0.0f;

    int cx = kScreenWidth / 2;
    int topY = vp.y + 34;

    // Firefox2Switch hero banner
    fillRoundedRect(cx - 210, topY, 44, 44, 22, t.accent);
    fillRoundedRect(cx - 196, topY + 10, 24, 24, 12, t.accentPurple);
    drawText(fontTitle_, "Firefox2Switch", cx - 152, topY + 6, t.textPrimary);
    drawText(fontSmall_, "Firefox Android-inspired Homebrew Browser for Nintendo Switch",
             cx - 210, topY + 52, t.textSecondary);

    // Big Fenix Search Pill
    int searchX = cx - 360;
    int searchY = topY + 86;
    int searchW = 720;
    int searchH = 54;
    fillRoundedRect(searchX, searchY, searchW, searchH, 27, t.surface);
    drawRect(searchX, searchY, searchW, searchH,
             (homeFocusIdx_ == 0) ? t.accent : t.border);
    std::string prompt = std::string("Search ") +
                         searchEngineName(state_.settings().searchEngine) +
                         " or type a URL...  (Press A or X)";
    drawText(fontBody_, prompt, searchX + 26, searchY + 16, t.textSecondary);
    addHitRegion(searchX, searchY, searchW, searchH, [this]() { openUrlPrompt(); });

    // Top Sites / Bookmarks 4x2 grid
    int gridY = searchY + 82;
    drawText(fontHeading_, "Shortcuts & Bookmarks", 110, gridY, t.textPrimary);

    int cardW = 248;
    int cardH = 88;
    int gapX = 22;
    int gapY = 18;
    int startX = 110;
    int startY = gridY + 38;

    const auto& bms = state_.bookmarks();
    int showCount = std::min(static_cast<int>(bms.size()), 8);
    for (int i = 0; i < showCount; ++i) {
        int col = i % 4;
        int row = i / 4;
        int x = startX + col * (cardW + gapX);
        int y = startY + row * (cardH + gapY);
        bool focused = (homeFocusIdx_ == i + 1);

        fillRoundedRect(x, y, cardW, cardH, 14, focused ? t.surfaceElevated : t.surface);
        drawRect(x, y, cardW, cardH, focused ? t.accent : t.border);

        // Site initial badge
        Color badgeColor = (i % 2 == 0) ? t.accent : t.accentPurple;
        fillRoundedRect(x + 14, y + 18, 42, 42, 10, badgeColor);
        std::string initial = bms[i].title.empty() ? "?" : bms[i].title.substr(0, 1);
        drawText(fontHeading_, initial, x + 28, y + 26, {255, 255, 255, 255});

        drawText(fontBody_, truncateText(fontBody_, bms[i].title, cardW - 76),
                 x + 68, y + 18, t.textPrimary);
        drawText(fontSmall_, truncateText(fontSmall_, bms[i].url, cardW - 76),
                 x + 68, y + 48, t.textSecondary);

        std::string url = bms[i].url;
        addHitRegion(x, y, cardW, cardH, [this, url]() { state_.navigateUrl(url); });
    }

    // Recent History preview strip at bottom of Home
    int histY = startY + 2 * (cardH + gapY) + 12;
    if (!state_.history().empty() && histY + 60 < vp.y + vp.h) {
        drawText(fontSmall_, "Recently Visited:", 110, histY, t.textSecondary);
        int hx = 110;
        int maxRecent = std::min(static_cast<int>(state_.history().size()), 3);
        for (int i = 0; i < maxRecent; ++i) {
            const auto& h = state_.history()[i];
            int chipW = 340;
            fillRoundedRect(hx, histY + 24, chipW, 36, 10, t.surface);
            drawText(fontSmall_, truncateText(fontSmall_, h.title, chipW - 24),
                     hx + 12, histY + 33, t.link);
            std::string url = h.url;
            addHitRegion(hx, histY + 24, chipW, 36, [this, url]() { state_.navigateUrl(url); });
            hx += chipW + 18;
        }
    }
}

void UiApp::renderWebPage(const Theme& t, const SDL_Rect& vp) {
    currentPageLinks_.clear();
    currentPageLinkYs_.clear();

    SDL_RenderSetClipRect(renderer_, &vp);

    Tab& tab = state_.activeTab();
    int contentX = 96;
    int contentW = kScreenWidth - 192;
    float curY = 24.0f;

    if (tab.isLoading && tab.document.blocks.empty()) {
        drawText(fontHeading_, "Loading " + truncateText(fontHeading_, tab.url, 700),
                 contentX, vp.y + 60, t.textPrimary);
        drawText(fontBody_, "Fetching via HTTPS (Firefox Android User-Agent)...",
                 contentX, vp.y + 100, t.textSecondary);
        SDL_RenderSetClipRect(renderer_, nullptr);
        return;
    }

    // Page header banner
    int bannerY = static_cast<int>(vp.y + curY - tab.scrollY);
    if (bannerY + 68 >= vp.y && bannerY <= vp.y + vp.h) {
        fillRoundedRect(contentX, bannerY, contentW, 64, 12, t.surface);
        drawText(fontHeading_, truncateText(fontHeading_, tab.title, contentW - 180),
                 contentX + 18, bannerY + 10, t.textPrimary);
        drawText(fontSmall_, truncateText(fontSmall_, tab.url, contentW - 180),
                 contentX + 18, bannerY + 38, t.textSecondary);

        bool bm = state_.isBookmarked(tab.url);
        fillRoundedRect(contentX + contentW - 140, bannerY + 14, 124, 36, 8,
                        bm ? t.accent : t.surfaceElevated);
        drawText(fontSmall_, bm ? "* Bookmarked" : "+ Bookmark",
                 contentX + contentW - 128, bannerY + 23,
                 bm ? Color{255, 255, 255, 255} : t.textPrimary);
        addHitRegion(contentX + contentW - 140, bannerY + 14, 124, 36,
                     [this]() { state_.toggleBookmarkCurrent(); });
    }
    curY += 86.0f;

    int linkIndex = 0;

    for (const auto& block : tab.document.blocks) {
        if (block.type == BlockType::Divider) {
            int drawY = static_cast<int>(vp.y + curY - tab.scrollY);
            if (drawY >= vp.y && drawY <= vp.y + vp.h) {
                fillRect(contentX, drawY + 8, contentW, 2, t.border);
            }
            curY += 20.0f;
            continue;
        }

        TTF_Font* font = fontBody_;
        Color col = t.textPrimary;
        int indent = 0;
        int lineHeight = 25;
        int extraPad = 10;

        switch (block.type) {
            case BlockType::Heading1:
                font = fontTitle_;
                lineHeight = 36;
                extraPad = 14;
                break;
            case BlockType::Heading2:
                font = fontHeading_;
                lineHeight = 29;
                extraPad = 12;
                break;
            case BlockType::Heading3:
                font = fontHeading_;
                col = t.accentPurple;
                lineHeight = 27;
                extraPad = 10;
                break;
            case BlockType::ListItem:
                indent = 24;
                break;
            case BlockType::Quote:
                indent = 24;
                col = t.textSecondary;
                break;
            case BlockType::CodeBlock:
                font = fontMono_;
                indent = 16;
                lineHeight = 22;
                break;
            case BlockType::Link:
                col = t.link;
                break;
            default:
                break;
        }

        std::string displayText = block.text;
        if (block.type == BlockType::ListItem) {
            displayText = "• " + displayText;
        } else if (block.type == BlockType::Link) {
            displayText = "-> " + displayText;
        }

        auto lines = wrapText(font, displayText, contentW - indent - 24);
        if (lines.empty()) continue;

        float blockHeight = static_cast<float>(lines.size() * lineHeight);
        int drawTop = static_cast<int>(vp.y + curY - tab.scrollY);
        int drawBottom = drawTop + static_cast<int>(blockHeight);

        if (block.type == BlockType::Link) {
            int myLinkIdx = linkIndex++;
            currentPageLinks_.push_back(block.href);
            currentPageLinkYs_.push_back(curY);

            if (drawBottom >= vp.y && drawTop <= vp.y + vp.h) {
                bool focused = (tab.focusedLinkIdx == myLinkIdx);
                if (focused) {
                    fillRoundedRect(contentX - 8, drawTop - 4, contentW + 16,
                                    static_cast<int>(blockHeight) + 8, 8, t.linkFocused);
                    drawRect(contentX - 8, drawTop - 4, contentW + 16,
                             static_cast<int>(blockHeight) + 8, t.accent);
                }
                std::string href = block.href;
                addHitRegion(contentX, std::max(drawTop, vp.y), contentW,
                             static_cast<int>(blockHeight) + 6,
                             [this, href]() { state_.navigateUrl(href); });
            }
        } else if (block.type == BlockType::CodeBlock && drawBottom >= vp.y && drawTop <= vp.y + vp.h) {
            fillRoundedRect(contentX, drawTop - 4, contentW,
                            static_cast<int>(blockHeight) + 8, 8, t.codeBg);
        } else if (block.type == BlockType::Quote && drawBottom >= vp.y && drawTop <= vp.y + vp.h) {
            fillRect(contentX + 6, drawTop, 4, static_cast<int>(blockHeight), t.accentPurple);
        }

        if (drawBottom >= vp.y && drawTop <= vp.y + vp.h) {
            int ly = drawTop;
            for (const auto& line : lines) {
                drawText(font, line, contentX + indent, ly, col);
                ly += lineHeight;
            }
        }

        curY += blockHeight + static_cast<float>(extraPad);
    }

    maxScrollY_ = std::max(0.0f, curY - static_cast<float>(vp.h) + 40.0f);
    if (tab.scrollY > maxScrollY_) tab.scrollY = maxScrollY_;

    // Scrollbar indicator
    if (maxScrollY_ > 0.0f) {
        int barTrackH = vp.h - 20;
        int thumbH = std::max(36, static_cast<int>(barTrackH * (vp.h / (curY + 40.0f))));
        int thumbY = vp.y + 10 + static_cast<int>((tab.scrollY / maxScrollY_) * (barTrackH - thumbH));
        fillRoundedRect(kScreenWidth - 16, thumbY, 8, thumbH, 4, t.border);
    }

    SDL_RenderSetClipRect(renderer_, nullptr);
}

void UiApp::renderTabTray(const Theme& t) {
    fillRect(0, 0, kScreenWidth, kScreenHeight, {0, 0, 0, 170});

    int boxX = 110;
    int boxY = 64;
    int boxW = kScreenWidth - 220;
    int boxH = kScreenHeight - 128;
    fillRoundedRect(boxX, boxY, boxW, boxH, 18, t.surface);
    drawRect(boxX, boxY, boxW, boxH, t.border);

    drawText(fontTitle_, "Open Tabs (" + std::to_string(state_.tabs().size()) + ")",
             boxX + 28, boxY + 20, t.textPrimary);

    // + New Tab button
    int newBtnX = boxX + boxW - 180;
    int newBtnY = boxY + 18;
    bool newFocused = (tabTrayFocusIdx_ == static_cast<int>(state_.tabs().size()));
    fillRoundedRect(newBtnX, newBtnY, 150, 40, 10, newFocused ? t.accent : t.accentPurple);
    drawText(fontBody_, "+ New Tab", newBtnX + 24, newBtnY + 9, {255, 255, 255, 255});
    addHitRegion(newBtnX, newBtnY, 150, 40, [this]() {
        state_.newTab("about:home");
        overlay_ = OverlayMode::None;
    });

    int cardW = 316;
    int cardH = 104;
    int startX = boxX + 28;
    int startY = boxY + 80;

    const auto& tabs = state_.tabs();
    for (size_t i = 0; i < tabs.size(); ++i) {
        int col = static_cast<int>(i % 3);
        int row = static_cast<int>(i / 3);
        int x = startX + col * (cardW + 20);
        int y = startY + row * (cardH + 18);
        bool active = (static_cast<int>(i) == state_.activeTabIndex());
        bool focused = (static_cast<int>(i) == tabTrayFocusIdx_);

        fillRoundedRect(x, y, cardW, cardH, 12, t.surfaceElevated);
        drawRect(x, y, cardW, cardH, focused ? t.accent : (active ? t.accentPurple : t.border));

        drawText(fontBody_, truncateText(fontBody_, tabs[i].title, cardW - 60),
                 x + 14, y + 18, t.textPrimary);
        drawText(fontSmall_, truncateText(fontSmall_, tabs[i].url, cardW - 28),
                 x + 14, y + 54, t.textSecondary);

        // Close button
        fillRoundedRect(x + cardW - 38, y + 12, 26, 26, 6, t.danger);
        drawText(fontSmall_, "X", x + cardW - 30, y + 16, {255, 255, 255, 255});

        int idx = static_cast<int>(i);
        addHitRegion(x, y, cardW - 42, cardH, [this, idx]() {
            state_.switchTab(idx);
            overlay_ = OverlayMode::None;
        });
        addHitRegion(x + cardW - 38, y + 12, 26, 26, [this, idx]() {
            state_.closeTab(idx);
        });
    }
}

void UiApp::renderMenuDrawer(const Theme& t) {
    fillRect(0, 0, kScreenWidth, kScreenHeight, {0, 0, 0, 150});

    int w = 420;
    int x = kScreenWidth - w - 24;
    int y = 52;
    int h = kScreenHeight - 104;
    fillRoundedRect(x, y, w, h, 18, t.surface);
    drawRect(x, y, w, h, t.border);

    drawText(fontHeading_, "Firefox2Switch Menu", x + 24, y + 20, t.textPrimary);

    const std::string items[kMenuItemCount] = {
        "+  New Tab",
        "*  Bookmarks (" + std::to_string(state_.bookmarks().size()) + ")",
        "H  History (" + std::to_string(state_.history().size()) + ")",
        state_.isBookmarked(state_.activeTab().url) ? "-  Remove Current Bookmark" : "+  Bookmark Current Page",
        "Y  Open in Switch Full WebKit",
        std::string("Theme: ") + (state_.settings().darkMode ? "Dark (Acorn)" : "Light (Acorn)"),
        std::string("Toolbar: ") + (state_.settings().bottomToolbar ? "Bottom (Android)" : "Top"),
        std::string("Search: ") + searchEngineName(state_.settings().searchEngine),
        std::string("Engine: ") + (state_.settings().preferWebKit ? "WebKit (Full)" : "Built-in Reader"),
        "Exit Firefox2Switch"
    };

    int itemY = y + 64;
    for (int i = 0; i < kMenuItemCount; ++i) {
        bool focused = (menuFocusIdx_ == i);
        fillRoundedRect(x + 16, itemY, w - 32, 44, 10,
                        focused ? t.surfaceElevated : t.surface);
        if (focused) {
            drawRect(x + 16, itemY, w - 32, 44, t.accent);
        }
        Color txtCol = (i == kMenuItemCount - 1) ? t.danger : t.textPrimary;
        drawText(fontBody_, items[i], x + 32, itemY + 11, txtCol);

        int idx = i;
        addHitRegion(x + 16, itemY, w - 32, 44, [this, idx]() {
            menuFocusIdx_ = idx;
            handleActionConfirm();
        });
        itemY += 52;
    }
}

void UiApp::renderBookmarksModal(const Theme& t) {
    fillRect(0, 0, kScreenWidth, kScreenHeight, {0, 0, 0, 170});
    int x = 160, y = 70, w = kScreenWidth - 320, h = kScreenHeight - 140;
    fillRoundedRect(x, y, w, h, 18, t.surface);
    drawRect(x, y, w, h, t.border);

    drawText(fontTitle_, "Bookmarks", x + 28, y + 20, t.textPrimary);
    drawText(fontSmall_, "[A] Open   [X] Delete   [B] Close", x + w - 280, y + 30, t.textSecondary);

    const auto& bms = state_.bookmarks();
    if (bms.empty()) {
        drawText(fontBody_, "No bookmarks saved yet.", x + 28, y + 90, t.textSecondary);
        return;
    }

    int rowY = y + 76;
    int maxVisible = 8;
    int start = std::max(0, listFocusIdx_ - maxVisible + 1);
    for (int i = start; i < static_cast<int>(bms.size()) && i < start + maxVisible; ++i) {
        bool focused = (i == listFocusIdx_);
        fillRoundedRect(x + 20, rowY, w - 40, 54, 10, focused ? t.surfaceElevated : t.bg);
        if (focused) drawRect(x + 20, rowY, w - 40, 54, t.accent);
        drawText(fontBody_, truncateText(fontBody_, bms[i].title, w - 90), x + 34, rowY + 6, t.textPrimary);
        drawText(fontSmall_, truncateText(fontSmall_, bms[i].url, w - 90), x + 34, rowY + 30, t.textSecondary);

        std::string url = bms[i].url;
        addHitRegion(x + 20, rowY, w - 40, 54, [this, url]() {
            state_.navigateUrl(url);
            overlay_ = OverlayMode::None;
        });
        rowY += 60;
    }
}

void UiApp::renderHistoryModal(const Theme& t) {
    fillRect(0, 0, kScreenWidth, kScreenHeight, {0, 0, 0, 170});
    int x = 160, y = 70, w = kScreenWidth - 320, h = kScreenHeight - 140;
    fillRoundedRect(x, y, w, h, 18, t.surface);
    drawRect(x, y, w, h, t.border);

    drawText(fontTitle_, "History", x + 28, y + 20, t.textPrimary);
    drawText(fontSmall_, "[A] Open   [X] Clear All   [B] Close", x + w - 300, y + 30, t.textSecondary);

    const auto& hist = state_.history();
    if (hist.empty()) {
        drawText(fontBody_, "No browsing history yet.", x + 28, y + 90, t.textSecondary);
        return;
    }

    int rowY = y + 76;
    int maxVisible = 8;
    int start = std::max(0, listFocusIdx_ - maxVisible + 1);
    for (int i = start; i < static_cast<int>(hist.size()) && i < start + maxVisible; ++i) {
        bool focused = (i == listFocusIdx_);
        fillRoundedRect(x + 20, rowY, w - 40, 54, 10, focused ? t.surfaceElevated : t.bg);
        if (focused) drawRect(x + 20, rowY, w - 40, 54, t.accent);
        drawText(fontBody_, truncateText(fontBody_, hist[i].title, w - 90), x + 34, rowY + 6, t.textPrimary);
        drawText(fontSmall_, truncateText(fontSmall_, hist[i].url, w - 90), x + 34, rowY + 30, t.textSecondary);

        std::string url = hist[i].url;
        addHitRegion(x + 20, rowY, w - 40, 54, [this, url]() {
            state_.navigateUrl(url);
            overlay_ = OverlayMode::None;
        });
        rowY += 60;
    }
}

void UiApp::renderUrlInputModal(const Theme& t) {
    fillRect(0, 0, kScreenWidth, kScreenHeight, {0, 0, 0, 175});
    int x = 220, y = 230, w = kScreenWidth - 440, h = 190;
    fillRoundedRect(x, y, w, h, 18, t.surface);
    drawRect(x, y, w, h, t.accent);

    drawText(fontHeading_, "Enter URL or Search Query", x + 28, y + 24, t.textPrimary);
    fillRoundedRect(x + 24, y + 72, w - 48, 50, 12, t.surfaceElevated);
    drawRect(x + 24, y + 72, w - 48, 50, t.accentPurple);

    std::string shown = inputBuffer_ + ((frameCount_ / 25) % 2 == 0 ? "|" : "");
    drawText(fontBody_, truncateText(fontBody_, shown, w - 80), x + 38, y + 86, t.textPrimary);
    drawText(fontSmall_, "Press Enter to Go  |  Esc to Cancel", x + 28, y + 140, t.textSecondary);
}

void UiApp::renderToast(const Theme& t) {
    std::string msg = state_.statusMessage();
    if (msg.empty()) return;

    int w = 520;
    int x = (kScreenWidth - w) / 2;
    int y = state_.settings().bottomToolbar ? (kScreenHeight - kToolbarHeight - 58) : (kScreenHeight - 62);
    fillRoundedRect(x, y, w, 42, 12, t.surfaceElevated);
    drawRect(x, y, w, 42, t.accent);
    drawText(fontSmall_, truncateText(fontSmall_, msg, w - 32), x + 16, y + 12, t.textPrimary);
}

void UiApp::setColor(const Color& c) {
    SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, c.a);
}

void UiApp::fillRect(int x, int y, int w, int h, const Color& c) {
    setColor(c);
    SDL_Rect r{x, y, w, h};
    SDL_RenderFillRect(renderer_, &r);
}

void UiApp::drawRect(int x, int y, int w, int h, const Color& c) {
    setColor(c);
    SDL_Rect r{x, y, w, h};
    SDL_RenderDrawRect(renderer_, &r);
}

void UiApp::fillRoundedRect(int x, int y, int w, int h, int radius, const Color& c) {
    if (w <= 0 || h <= 0) return;
    int r = std::min(radius, std::min(w / 2, h / 2));
    setColor(c);

    SDL_Rect mid{x + r, y, w - 2 * r, h};
    SDL_RenderFillRect(renderer_, &mid);
    SDL_Rect left{x, y + r, r, h - 2 * r};
    SDL_RenderFillRect(renderer_, &left);
    SDL_Rect right{x + w - r, y + r, r, h - 2 * r};
    SDL_RenderFillRect(renderer_, &right);

    for (int dy = 0; dy < r; ++dy) {
        int dx = static_cast<int>(std::sqrt(static_cast<double>(r * r - (r - dy) * (r - dy))));
        int span = r - dx;
        SDL_RenderDrawLine(renderer_, x + span, y + dy, x + w - span - 1, y + dy);
        SDL_RenderDrawLine(renderer_, x + span, y + h - 1 - dy, x + w - span - 1, y + h - 1 - dy);
    }
}

int UiApp::drawText(TTF_Font* font, const std::string& text, int x, int y,
                    const Color& c, int maxWidth) {
    if (!font || text.empty()) return 0;
    std::string safe = (maxWidth > 0) ? truncateText(font, text, maxWidth) : text;
    SDL_Color sc{c.r, c.g, c.b, c.a};
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, safe.c_str(), sc);
    if (!surf) return 0;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer_, surf);
    int h = surf->h;
    if (tex) {
        SDL_Rect dst{x, y, surf->w, surf->h};
        SDL_RenderCopy(renderer_, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
    return h;
}

std::string UiApp::truncateText(TTF_Font* font, const std::string& text, int maxWidth) {
    if (!font || maxWidth <= 0) return text;
    int w = 0, h = 0;
    if (TTF_SizeUTF8(font, text.c_str(), &w, &h) == 0 && w <= maxWidth) {
        return text;
    }

    std::string out = text;
    while (out.size() > 3) {
        out.pop_back();
        // Avoid cutting inside a UTF-8 continuation byte
        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) {
            out.pop_back();
        }
        std::string candidate = out + "...";
        if (TTF_SizeUTF8(font, candidate.c_str(), &w, &h) == 0 && w <= maxWidth) {
            return candidate;
        }
    }
    return "...";
}

std::vector<std::string> UiApp::wrapText(TTF_Font* font, const std::string& text, int maxWidth) {
    std::vector<std::string> lines;
    if (!font || text.empty() || maxWidth <= 40) return lines;

    std::string current;
    size_t i = 0;
    while (i < text.size()) {
        size_t nextSpace = text.find(' ', i);
        if (nextSpace == std::string::npos) nextSpace = text.size();
        std::string word = text.substr(i, nextSpace - i);
        i = (nextSpace < text.size()) ? nextSpace + 1 : text.size();

        if (word.empty()) continue;
        std::string candidate = current.empty() ? word : (current + " " + word);
        int w = 0, h = 0;
        if (TTF_SizeUTF8(font, candidate.c_str(), &w, &h) == 0 && w <= maxWidth) {
            current = std::move(candidate);
        } else {
            if (!current.empty()) {
                lines.push_back(std::move(current));
            }
            current = std::move(word);
        }
    }
    if (!current.empty()) {
        lines.push_back(std::move(current));
    }
    return lines;
}

void UiApp::addHitRegion(int x, int y, int w, int h, std::function<void()> fn) {
    hitRegions_.push_back({SDL_Rect{x, y, w, h}, std::move(fn)});
}

} // namespace f2s
