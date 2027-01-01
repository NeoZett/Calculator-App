// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef CALCULATOR_CLI_OPTIONS_HPP
#define CALCULATOR_CLI_OPTIONS_HPP

#include <calculus/mathparser.hpp>

#include <ostream>
#include <string>
#include <vector>

namespace Calculator
{
    enum class ActionKind { Evaluate, Script, ExpressionFile };

    struct Action
    {
        ActionKind kind;
        std::string value;
    };

    struct Options
    {
        std::vector<Action> actions;    // run in the order given
        bool keep_open = false;
        bool show_help = false;
    };

    void print_usage(std::ostream& out, const char* program);

    // Reads every argument before anything runs, so a typo has no side effects.
    Options parse_options(int argc, char* argv[]);

    // Returns false if the action asked to quit.
    bool perform(const Action& action, MathParser::LookupTable& lookup);
}

#endif /* CALCULATOR_CLI_OPTIONS_HPP */
