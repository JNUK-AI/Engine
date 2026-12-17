#include "Test.h"
#include <iostream>

/// Dispatch one model verification objective per CTest invocation.
int main(int argc, char** argv)
{
    try {
        if (argc < 2 || argc > 3)
            return 2;
        std::string_view suite = argv[1];
        if (suite == "Filtering")
            Test::filtering();
        else if (suite == "Input")
            Test::input();
        else if (suite == "Bounds")
            Test::bounds();
        else if (suite == "Processing")
            Test::processing();
        else if (suite == "OutputMovie")
            Test::outputMovie(argc == 3 ? argv[2] : nullptr);
        else if (suite == "Pictures")
            Test::pictures();
        else if (suite == "Sound")
            Test::sound();
        else if (suite == "Lifecycle") {
            Test::videoLifecycle();
            Test::audioLifecycle();
        } else
            return 2;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
