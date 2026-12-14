#include "ui/PulsePathApp.h"

int main() {
    PulsePathApp app;
    if (app.start()) app.run();
    return 0;
}
