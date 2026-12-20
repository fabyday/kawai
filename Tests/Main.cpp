#include "ServiceTests.h"

#include <exception>
#include <iostream>
#include <string_view>

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        return 2;
    }
    const std::string_view scenario = argv[1];
    try
    {
        if (scenario == "rollback" || scenario == "lifecycle" || scenario == "reentrancy")
        {
            Kawai::Tests::testLifecycle(scenario);
        }
        else
        {
            Kawai::Tests::testDependencies(scenario);
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << scenario << ": " << error.what() << '\n';
        return 1;
    }
    return 0;
}
