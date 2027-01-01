// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#include "Builtins.hpp"
#include "CliOptions.hpp"
#include "Session.hpp"

#include <iostream>

int main(int argc, char* argv[])
{
    if (argc <= 1)
        return Calculator::run();

    Calculator::Options options;
    try
    {
        options = Calculator::parse_options(argc, argv);
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Error: " << ex.what() << '\n';
        Calculator::print_usage(std::cerr, argv[0]);
        return 2;
    }

    if (options.show_help)
    {
        Calculator::print_usage(std::cout, argv[0]);
        return 0;
    }

    MathParser::LookupTable lookup;
    Calculator::register_builtins(lookup);
    int exit_code = 0;

    try
    {
        for (const Calculator::Action& action : options.actions)
        {
            if (!Calculator::perform(action, lookup))
                return 0;   // "quit" wins over -c
        }
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Error: " << ex.what() << '\n';
        exit_code = 1;      // later actions may depend on this one, so stop
    }

    // The same table is passed on, so definitions survive into the session.
    return options.keep_open ? Calculator::run(lookup) : exit_code;
}
