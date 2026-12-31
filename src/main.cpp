#include "inkflow/app/Application.hpp"

#include <cstdio>
#include <exception>

int main() {
    try {
        inkflow::app::Application app;
        return app.run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Fatal error: %s\n", e.what());
        return 1;
    }
}
