// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#include "CliOptions.hpp"
#include "FileRunner.hpp"
#include "Session.hpp"

#include <sstream>
#include <stdexcept>

namespace Calculator
{
    void print_usage(std::ostream& out, const char* program)
    {
        out << "Usage: " << program << " [options]\n"
            << "  (no options)                 Open the calculator\n"
            << "  <file>                       Run a file line by line (same as -s)\n"
            << "  -e, --eval <line>            Run one calculator line\n"
            << "  -s, --script <file>          Run a file line by line\n"
            << "  -x, --expr-file <file>       Evaluate a whole file as one expression\n"
            << "  -c, --continue               Open the calculator afterwards\n"
            << "  -h, --help                   Show this text\n"
            << "-e, -s and -x can be repeated and share variables and functions.\n";
    }

    Options parse_options(int argc, char* argv[])
    {
        Options options;

        for (int i = 1; i < argc; ++i)
        {
            const std::string flag = argv[i];

            if (flag == "-c" || flag == "--continue")
            {
                options.keep_open = true;
                continue;
            }
            if (flag == "-h" || flag == "--help")
            {
                options.show_help = true;
                continue;
            }

            ActionKind kind;
            if (flag == "-e" || flag == "--eval")
                kind = ActionKind::Evaluate;
            else if (flag == "-s" || flag == "--script")
                kind = ActionKind::Script;
            else if (flag == "-x" || flag == "--expr-file")
                kind = ActionKind::ExpressionFile;
            else if (!flag.empty() && flag.front() != '-')
            {
                // Bare file path (e.g. "Open with..." or drag-and-drop) defaults to -s
                options.actions.push_back({ ActionKind::Script, flag });
                options.keep_open = true;
                continue;
            }
            else
                throw std::invalid_argument("unknown option: " + flag);

            if (++i == argc)
                throw std::invalid_argument(flag + " needs a value");

            options.actions.push_back({ kind, argv[i] });
        }

        return options;
    }

    bool perform(const Action& action, MathParser::LookupTable& lookup)
    {
        switch (action.kind)
        {
        case ActionKind::Evaluate:
        {
            // Empty input: "-e solve" fails cleanly instead of waiting for lines.
            std::istringstream no_input;
            return execute_command(action.value, no_input, lookup, false);
        }
        case ActionKind::Script:
            return run_file_script(action.value, lookup, 0, execute_command);

        case ActionKind::ExpressionFile:
            run_file_expression(action.value, lookup);
            return true;
        }

        return true;
    }
}
