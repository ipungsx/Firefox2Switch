#include "platform.hpp"

#include <cstring>
#include <sys/stat.h>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace f2s::platform {

bool init() {
#ifdef __SWITCH__
    romfsInit();
    socketInitializeDefault();
    nifmInitialize(NifmServiceType_User);
#endif
    ensureDataDir();
    return true;
}

void shutdown() {
#ifdef __SWITCH__
    nifmExit();
    socketExit();
    romfsExit();
#endif
}

std::string fontBasePath() {
#ifdef __SWITCH__
    return "romfs:/fonts/";
#else
    return "romfs/fonts/";
#endif
}

std::string dataFilePath() {
#ifdef __SWITCH__
    return "sdmc:/switch/Firefox2Switch/data.json";
#else
    return "firefox2switch_data.json";
#endif
}

void ensureDataDir() {
#ifdef __SWITCH__
    mkdir("sdmc:/switch", 0755);
    mkdir("sdmc:/switch/Firefox2Switch", 0755);
#endif
}

bool showNativeKeyboard(const std::string& header,
                        const std::string& guide,
                        const std::string& initialText,
                        std::string& outText) {
#ifdef __SWITCH__
    SwkbdConfig kbd;
    Result rc = swkbdCreate(&kbd, 0);
    if (R_FAILED(rc)) {
        return false;
    }

    swkbdConfigMakePresetDefault(&kbd);
    swkbdConfigSetType(&kbd, SwkbdType_Normal);
    swkbdConfigSetHeaderText(&kbd, header.c_str());
    swkbdConfigSetGuideText(&kbd, guide.c_str());
    swkbdConfigSetInitialText(&kbd, initialText.c_str());
    swkbdConfigSetOkButtonText(&kbd, "Go");
    swkbdConfigSetStringLenMax(&kbd, 512);

    char buf[516] = {0};
    rc = swkbdShow(&kbd, buf, sizeof(buf) - 1);
    swkbdClose(&kbd);

    if (R_SUCCEEDED(rc)) {
        outText = std::string(buf);
        return true;
    }
    return false;
#else
    (void)header;
    (void)guide;
    (void)initialText;
    (void)outText;
    return false;
#endif
}

bool launchWebApplet(const std::string& url, std::string& errorOut) {
#ifdef __SWITCH__
    if (url.empty() || url.rfind("about:", 0) == 0) {
        errorOut = "Enter an http:// or https:// URL first.";
        return false;
    }

    WebCommonConfig config;
    WebCommonReply reply;
    Result rc = webPageCreate(&config, url.c_str());
    if (R_FAILED(rc)) {
        errorOut = "webPageCreate failed (run via Title Override for full Web Applet).";
        return false;
    }

    webConfigSetWhitelist(&config, "^http.*");
    webConfigSetFooter(&config, true);
    webConfigSetPointer(&config, true);
    webConfigSetJsExtension(&config, true);
    webConfigSetTouchEnabledOnContents(&config, true);

    rc = webConfigShow(&config, &reply);
    if (R_FAILED(rc)) {
        errorOut = "Web Applet exited with error (check internet connection or Title Override).";
        return false;
    }
    return true;
#else
    (void)url;
    errorOut = "Switch WebKit Applet is only available on Nintendo Switch hardware.";
    return false;
#endif
}

bool isSwitch() {
#ifdef __SWITCH__
    return true;
#else
    return false;
#endif
}

} // namespace f2s::platform
