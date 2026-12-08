#include "Application/Application.h"
#include <exception>
#include <iostream>

int main(int argc, char* argv[])
{
    try
    {
        Application app(argc, argv);
        return app.run();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
