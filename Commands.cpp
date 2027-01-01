// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#include "Commands.hpp"
#include "LinearSolver.hpp"
#include "TextUtils.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace Calculator
{
    namespace
    {
        // Position of "->" outside any parentheses, or npos.
        std::size_t find_arrow(const std::string& s)
        {
            int depth = 0;
            for (std::size_t i = 0; i + 1 < s.size(); ++i)
            {
                if (s[i] == '(') ++depth;
                else if (s[i] == ')') --depth;
                else if (depth == 0 && s[i] == '-' && s[i + 1] == '>') return i;
            }
            return std::string::npos;
        }

        // Reads lines until a blank one. Interactively, a bad line is reported and
        // can be retyped. In a script it aborts the block, but the remaining block
        // lines are still consumed so they do not run as commands.
        template <typename Consume>
        void read_block(std::istream& in, bool interactive, const char* prompt, Consume consume)
        {
            std::string line;
            std::string failure;

            while (true)
            {
                if (interactive)
                    std::cout << prompt;
                if (!std::getline(in, line))
                    break;

                line = trim(line);
                if (line.empty())
                    break;
                if (line.front() == '#')
                    continue;

                try
                {
                    consume(line);
                }
                catch (const std::exception& ex)
                {
                    if (interactive)
                        std::cout << "  ! " << ex.what() << " (line ignored)\n";
                    else if (failure.empty())
                        failure = ex.what();
                }
            }

            if (!failure.empty())
                throw std::runtime_error(failure);
        }
    }

    void handle_assignment(const std::string& line, std::size_t eq_pos,
                           MathParser::LookupTable& lookup)
    {
        const std::string lhs = trim(line.substr(0, eq_pos));
        const std::string rhs = trim(line.substr(eq_pos + 1));

        const std::size_t lparen = lhs.find('(');
        if (lparen != std::string::npos && lhs.back() == ')')
        {
            const std::string name = trim(lhs.substr(0, lparen));
            if (!is_valid_identifier(name))
                throw std::invalid_argument("invalid function name: " + name);

            const auto params = split_commas(lhs.substr(lparen + 1, lhs.size() - lparen - 2));
            for (const std::string& param : params)
            {
                if (!is_valid_identifier(param))
                    throw std::invalid_argument("invalid parameter name: " + param);
            }

            lookup.define(name, params, rhs);
            std::cout << "  + defined function " << name << '\n';
            return;
        }

        if (!is_valid_identifier(lhs))
            throw std::invalid_argument("invalid variable name: " + lhs);

        const double value = MathParser::evaluate(rhs, lookup);
        lookup.set(lhs, value);
        std::cout << "  = " << lhs << " <- " << format(value) << '\n';
    }

    bool handle_calculus_command(const std::string& line, MathParser::LookupTable& lookup)
    {
        const std::size_t space = line.find_first_of(" \t");
        if (space == std::string::npos)
            return false;

        std::string name = line.substr(0, space);
        if (!math_is_binder(name.c_str()))
            return false;

        const std::string args = trim(line.substr(space + 1));
        const std::size_t arrow = find_arrow(args);
        const bool four = name == "int" || name == "sum" || name == "prod";
        const std::string usage = "usage: " + name +
            (four ? " <expr>, <var>, <a> -> <b>" : " <expr>, <var> -> <value>");

        if (arrow == std::string::npos)
        {
            // "lim (x, x, 0)" is an ordinary call with a space in it.
            if (!args.empty() && args.front() == '(')
                return false;
            throw std::invalid_argument(usage);
        }

        const auto left = split_commas(args.substr(0, arrow));
        const std::string right = trim(args.substr(arrow + 2));
        if (left.size() != (four ? 3u : 2u) || right.empty())
            throw std::invalid_argument(usage);

        if (name == "roots")
            name = "root";

        std::string call = name + "(";
        for (const std::string& part : left)
            call += part + ", ";
        call += right + ")";

        bool one_sided = false;
        const double value = MathParser::evaluate(
            MathParser::Program(call), lookup, &one_sided);

        if (name == "root")
            std::cout << "  -> " << left[1] << " = " << format(value) << '\n';
        else
            std::cout << "  -> " << format(value) << (one_sided ? " (one-sided)" : "") << '\n';

        return true;
    }

    // Reduced fraction via continued fractions.
    void handle_fraction_command(const std::string& expr, MathParser::LookupTable& lookup)
    {
        const double value = MathParser::evaluate(expr, lookup);
        if (!std::isfinite(value) || std::fabs(value) > 1e12)
            throw std::runtime_error("value is too large to show as a fraction");

        constexpr long long max_den = 1000000;
        const double x = std::fabs(value);
        const double tol = 1e-12 * x; // relative, so tiny values do not become 0

        long long h1 = 1, h2 = 0;
        long long k1 = 0, k2 = 1;
        double b = x;

        for (int i = 0; i < 64; ++i)
        {
            const double whole = std::floor(b);
            // Checked as doubles first: converting a huge value is undefined.
            if (i > 0 && (whole > static_cast<double>(max_den) ||
                whole * static_cast<double>(k1) + static_cast<double>(k2) > max_den))
                break;

            const long long a = static_cast<long long>(whole);
            const long long h = a * h1 + h2;
            const long long k = a * k1 + k2;

            h2 = h1; h1 = h;
            k2 = k1; k1 = k;

            if (std::fabs(x - static_cast<double>(h1) / static_cast<double>(k1)) <= tol ||
                b - whole <= 0.0)
                break;

            b = 1.0 / (b - whole);
        }

        const bool exact =
            std::fabs(x - static_cast<double>(h1) / static_cast<double>(k1)) <= 1e-14 * x;
        if (value < 0.0)
            h1 = -h1;

        std::cout << (exact ? "  -> " : "  ~> ") << h1;
        if (k1 != 1)
            std::cout << "/" << k1 << "  (" << format(value) << ")";
        std::cout << (exact ? "\n" : "  (approximation)\n");
    }

    void handle_stats_command(const std::string& args, MathParser::LookupTable& lookup)
    {
        const auto parts = split_commas(args);
        if (parts.empty())
            throw std::invalid_argument("usage: stats <n1>, <n2>, ...");

        std::vector<double> values;
        values.reserve(parts.size());
        for (const std::string& part : parts)
            values.push_back(MathParser::evaluate(part, lookup));

        const std::size_t n = values.size();
        const double sum = std::accumulate(values.begin(), values.end(), 0.0);
        const double mean = sum / static_cast<double>(n);

        std::vector<double> sorted = values;
        std::sort(sorted.begin(), sorted.end());
        const double median = (n % 2 == 1)
            ? sorted[n / 2]
            : 0.5 * (sorted[n / 2 - 1] + sorted[n / 2]);

        double sq_sum = 0.0;
        for (double v : values)
            sq_sum += (v - mean) * (v - mean);

        std::cout << "  count  : " << n << '\n'
            << "  sum    : " << format(sum) << '\n'
            << "  mean   : " << format(mean) << '\n'
            << "  median : " << format(median) << '\n'
            << "  min    : " << format(sorted.front()) << '\n'
            << "  max    : " << format(sorted.back()) << '\n'
            << "  stddev : "
            << (n > 1 ? format(std::sqrt(sq_sum / static_cast<double>(n - 1))) : "n/a")
            << " (sample)\n";
    }

    void handle_regress_command(std::istream& in, MathParser::LookupTable& lookup,
                                bool interactive)
    {
        if (interactive)
            std::cout << "  Enter (x, y) pairs (comma or space separated; blank line to fit):\n";

        std::vector<double> xs;
        std::vector<double> ys;

        read_block(in, interactive, "  pt> ", [&](const std::string& line)
        {
            std::vector<std::string> pair = split_commas(line);
            if (pair.size() == 1)
            {
                std::istringstream words(line);
                pair.clear();
                for (std::string word; words >> word;)
                    pair.push_back(word);
            }
            if (pair.size() != 2)
                throw std::invalid_argument("expected two values: x, y");

            const double x = MathParser::evaluate(pair[0], lookup);
            const double y = MathParser::evaluate(pair[1], lookup);
            if (!std::isfinite(x) || !std::isfinite(y))
                throw std::invalid_argument("points must be finite");
            xs.push_back(x);
            ys.push_back(y);
        });

        const std::size_t n = xs.size();
        if (n < 2)
            throw std::invalid_argument("linear regression requires at least 2 points");

        const double mean_x = std::accumulate(xs.begin(), xs.end(), 0.0) / static_cast<double>(n);
        const double mean_y = std::accumulate(ys.begin(), ys.end(), 0.0) / static_cast<double>(n);

        // Sums about the mean avoid cancellation when x values are large.
        double sxx = 0.0, sxy = 0.0, syy = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            const double dx = xs[i] - mean_x;
            const double dy = ys[i] - mean_y;
            sxx += dx * dx;
            sxy += dx * dy;
            syy += dy * dy;
        }

        if (sxx == 0.0)
            throw std::runtime_error("vertical line (all x values are equal)");

        const double slope = sxy / sxx;
        const double intercept = mean_y - slope * mean_x;
        const double r2 = syy == 0.0 ? 1.0 : (sxy * sxy) / (sxx * syy);

        std::cout << "  -> y = " << format(slope) << " * x + " << format(intercept) << '\n'
            << "  -> R^2 = " << format(r2) << "  (n = " << n << ")\n";
    }

    void handle_solve_command(std::istream& in, MathParser::LookupTable& lookup,
                              bool interactive)
    {
        if (interactive)
            std::cout << "  Enter equations (blank line to solve):\n";

        MathParser::LookupTable constants = lookup.without_variables();
        std::vector<Linear> equations;

        read_block(in, interactive, "  eq> ", [&](const std::string& line)
        {
            equations.push_back(parse_equation(line, constants));
        });

        for (const auto& [name, value] : solve_linear_system(equations))
            std::cout << "  -> " << name << " = " << format(value) << '\n';
    }
}
