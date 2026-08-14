#include <cstdio>

#include "app/app.h"
#include "core/log.h"

// The SDL port initialises the user service itself while opening the pad and
// video devices; initialising it here first makes that fail, so main only sets
// up logging and hands control to the app.
int main(int, char**) {
    setvbuf(stdout, nullptr, _IONBF, 0);

    app::App app;
    if (!app.init()) {
        LOGE("initialisation failed — exiting");
        app.shutdown();
        return 1;
    }

    app.run();
    app.shutdown();
    return 0;
}
