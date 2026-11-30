#include <iostream>
#include <string_view>

#include "core/version.hpp"

namespace {

void print_usage(std::ostream& out) {
    out << "usage: lmcli <command>\n"
           "\n"
           "commands:\n"
           "  --version   print version and git hash\n"
           "  --help      show this help\n";
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        print_usage(std::cerr);
        return 2;
    }

    const std::string_view arg = argv[1];
    if (arg == "--version") {
        std::cout << lm::version_string() << '\n';
        return 0;
    }
    if (arg == "--help" || arg == "-h") {
        print_usage(std::cout);
        return 0;
    }

    std::cerr << "lmcli: unknown command '" << arg << "'\n\n";
    print_usage(std::cerr);
    return 2;
}
