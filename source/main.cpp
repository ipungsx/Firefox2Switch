#include "browser_state.hpp"
#include "net_client.hpp"
#include "platform.hpp"
#include "ui_renderer.hpp"

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    f2s::platform::init();
    f2s::net::init();

    {
        f2s::BrowserState state(f2s::platform::dataFilePath());
        f2s::UiApp app(state);
        if (app.init()) {
            app.run();
        }
    }

    f2s::net::shutdown();
    f2s::platform::shutdown();
    return 0;
}
