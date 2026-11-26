#pragma once

#include "browser_state.hpp"
#include "theme.hpp"

#include <SDL.h>
#include <SDL_ttf.h>

#include <functional>
#include <string>
#include <vector>

namespace f2s {

enum class OverlayMode {
    None,
    TabTray,
    Menu,
    Bookmarks,
    History,
    UrlInput // Used on desktop or if Switch swkbd is unavailable
};

class UiApp {
public:
    explicit UiApp(BrowserState& state);
    ~UiApp();

    bool init();
    void run();

private:
    struct HitRegion {
        SDL_Rect rect;
        std::function<void()> onClick;
    };

    // Input handling
    void handleEvents();
    void handleActionConfirm();
    void handleActionBack();
    void handleActionUp();
    void handleActionDown();
    void handleActionLeft();
    void handleActionRight();
    void openUrlPrompt();
    void openInWebApplet();
    void handleTouchOrClick(int x, int y);

    // Rendering
    void render();
    void renderStatusBar(const Theme& t);
    void renderToolbar(const Theme& t, int y);
    void renderHomePage(const Theme& t, const SDL_Rect& viewport);
    void renderWebPage(const Theme& t, const SDL_Rect& viewport);
    void renderTabTray(const Theme& t);
    void renderMenuDrawer(const Theme& t);
    void renderBookmarksModal(const Theme& t);
    void renderHistoryModal(const Theme& t);
    void renderUrlInputModal(const Theme& t);
    void renderToast(const Theme& t);

    // Drawing primitives
    void setColor(const Color& c);
    void fillRect(int x, int y, int w, int h, const Color& c);
    void drawRect(int x, int y, int w, int h, const Color& c);
    void fillRoundedRect(int x, int y, int w, int h, int radius, const Color& c);
    int drawText(TTF_Font* font, const std::string& text, int x, int y,
                 const Color& c, int maxWidth = 0);
    std::vector<std::string> wrapText(TTF_Font* font, const std::string& text, int maxWidth);
    std::string truncateText(TTF_Font* font, const std::string& text, int maxWidth);
    void addHitRegion(int x, int y, int w, int h, std::function<void()> fn);

    BrowserState& state_;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Joystick* joystick_ = nullptr;

    TTF_Font* fontTitle_ = nullptr;
    TTF_Font* fontHeading_ = nullptr;
    TTF_Font* fontBody_ = nullptr;
    TTF_Font* fontSmall_ = nullptr;
    TTF_Font* fontMono_ = nullptr;

    bool running_ = true;
    OverlayMode overlay_ = OverlayMode::None;

    // Focus indices for Joy-Con / Keyboard navigation
    int homeFocusIdx_ = 0;     // 0 = Search bar, 1..N = Bookmarks
    int menuFocusIdx_ = 0;
    int listFocusIdx_ = 0;
    int tabTrayFocusIdx_ = 0;

    // Built-in text input buffer (Desktop fallback)
    std::string inputBuffer_;

    // Touch drag scrolling state
    bool touchDragging_ = false;
    int touchStartY_ = 0;
    int touchLastY_ = 0;
    bool touchMoved_ = false;

    // Frame animation counter & cached page metrics
    uint32_t frameCount_ = 0;
    float maxScrollY_ = 0.0f;
    std::vector<std::string> currentPageLinks_;
    std::vector<float> currentPageLinkYs_;
    std::vector<HitRegion> hitRegions_;
};

} // namespace f2s
