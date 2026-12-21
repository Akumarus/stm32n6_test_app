#include "app.hpp"

App app;

extern "C" int main(void)
{
    app.Init();

    while (1) {
        app.Run();
    }
}
