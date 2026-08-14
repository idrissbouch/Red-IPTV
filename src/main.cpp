#include <orbis/UserService.h>
#include <orbis/libkernel.h>

#include "app/app.h"
#include "core/log.h"

int main(int, char**) {
    // The user service must be up before SDL opens the video/pad devices.
    OrbisUserServiceInitializeParams params{};
    params.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&params);

    app::App app;
    if (!app.init()) {
        LOGE("initialisation failed — exiting");
        app.shutdown();
        sceUserServiceTerminate();
        return 1;
    }

    app.run();
    app.shutdown();
    sceUserServiceTerminate();
    return 0;
}
