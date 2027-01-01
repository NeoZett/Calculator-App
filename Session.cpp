// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#include "Session.hpp"
#include "Builtins.hpp"
#include "Commands.hpp"
#include "FileRunner.hpp"
#include "TextUtils.hpp"

#include <cstdlib>
#include <iostream>

namespace Calculator
{
    void print_banner()
    {
        std::cout << "+----------------------------------------------------------+\n"
            << "|                    Math CLI Calculator                   |\n"
            << "+----------------------------------------------------------+\n";
    }

    void print_help()
    {
        std::cout << "  <expr>                    Evaluate: 2x, 2pi, 5!, -2^2\n"
            << "  <var> = <expr>            Define a variable\n"
            << "  f(a, b) = <expr>          Define a custom function\n"
            << "------------------------------------------------------------\n"
            << "  Usable inside any expression:\n"
            << "  lim(e, x, a)              Limit as x -> a (a may be inf)\n"
            << "  deriv(e, x, a)            Derivative at x = a\n"
            << "  int(e, x, a, b)           Integral from a to b\n"
            << "  root(e, x, guess)         Solve e = 0 (Newton)\n"
            << "  sum(e, x, a, b)           Summation (Big Sigma) a..b\n"
            << "  prod(e, x, a, b)          Product (Big Pi) a..b\n"
            << "  Command forms also work:  int <e>, <x>, <a> -> <b>\n"
            << "------------------------------------------------------------\n"
            << "  frac <expr>               Convert result to reduced fraction\n"
            << "  stats <n1>, <n2>, ...     Mean, median, min, max, std dev\n"
            << "  regress                   Linear regression (y = mx + b, R^2)\n"
            << "  solve                     Solve a linear equation system\n"
            << "  file                      Load expression or command script\n"
            << "  help / clear / quit       Show menu / Clear screen / exit\n"
            << "------------------------------------------------------------\n";
    }

    bool execute_command(const std::string& raw_line, std::istream& in,
                         MathParser::LookupTable& lookup, bool interactive, int depth)
    {
        const std::string line = trim(raw_line);
        if (line.empty())
            return true;
        if (line == "quit" || line == "exit")
            return false;

        if (line == "help")
            print_help();
        else if (line == "clear")
        {
#if defined _WIN32
            std::system("cls");
#elif defined (__LINUX__) || defined(__gnu_linux__) || defined(__linux__)
            std::system("clear");
#elif defined (__APPLE__)
            std::system("clear");
#endif
            print_banner();
        }
        else if (line == "file")
            return handle_file_command(in, lookup, interactive, depth, execute_command);
        else if (line == "solve")
            handle_solve_command(in, lookup, interactive);
        else if (line == "regress")
            handle_regress_command(in, lookup, interactive);
        else if (line.rfind("frac ", 0) == 0)
            handle_fraction_command(line.substr(5), lookup);
        else if (line.rfind("stats ", 0) == 0)
            handle_stats_command(line.substr(6), lookup);
        else if (handle_calculus_command(line, lookup))
            return true;
        else if (const std::size_t eq = line.find('='); eq != std::string::npos)
            handle_assignment(line, eq, lookup);
        else
        {
            bool one_sided = false;
            const double value = MathParser::evaluate(
                MathParser::Program(line), lookup, &one_sided);
            std::cout << "  -> " << format(value) << (one_sided ? " (one-sided)" : "") << '\n';
        }

        return true;
    }

    int run(MathParser::LookupTable& lookup)
    {
        print_banner();
        print_help();

        std::string line;
        while (std::cout << "> " && std::getline(std::cin, line))
        {
            try
            {
                if (!execute_command(line, std::cin, lookup, true))
                    break;
            }
            catch (const std::exception& ex)
            {
                std::cout << "  ! Error: " << ex.what() << '\n';
            }
        }
        return 0;
    }

    int run()
    {
        MathParser::LookupTable lookup;
        register_builtins(lookup);
        return run(lookup);
    }
}
