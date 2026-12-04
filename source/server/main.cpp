#include <exception>

import Application;
import Application.ServerLaunchParameters;

int main(int argc, char* argv[])
{
    try {
        Soldank::Application application(Soldank::ParseServerPort(argc, argv));
        application.Run();
    } catch (const std::exception& /*exception*/) {
        return 1;
    }

    return 0;
}
