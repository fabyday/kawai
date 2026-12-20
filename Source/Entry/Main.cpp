#include "Core/Application.h"

#include <Windows.h>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int)
{
    Kawai::Core::Application application;
    return application.run(commandLine);
}
