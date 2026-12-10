#include "PrototypeApp/Window.h"

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int showCommand) {
    Lost::Window app;
    return app.Run(instance,showCommand);
}
