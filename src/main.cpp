#include "gui/Application.h"
#include <cstdio>
#include <memory>

int main(int argc, char* argv[]) {
    // On the heap: it holds every machine's memory and screens, which is more
    // than the 1 MB stack a Windows program gets.
    auto app = std::make_unique<Application>();
    if (!app->init()) {
        std::fprintf(stderr, "Failed to initialize application.\n");
        return 1;
    }
    app->openFromCommandLine(argc, argv);
    app->run();
    return 0;
}
