// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#include "Builtins.hpp"

#include <calculus/mathequations.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>

namespace Calculator
{
    namespace
    {
        void require_args(std::size_t count, std::size_t expected, const std::string& name)
        {
            if (count != expected)
            {
                throw std::invalid_argument(
                    name + " expects " + std::to_string(expected) + " argument(s)");
            }
        }

        void bind_unary(MathParser::LookupTable& lookup, const char* name, double (*fn)(double))
        {
            lookup.set_function(name, [name, fn](const double* args, std::size_t count) {
                require_args(count, 1, name);
                const double result = fn(args[0]);
                if (std::isnan(result))
                    throw std::domain_error(std::string(name) + ": argument is outside the domain");
                return result;
            });
        }

        void require_integers(const double* args, const char* name)
        {
            if (std::floor(args[0]) != args[0] || std::floor(args[1]) != args[1] || args[0] < 0.0)
                throw std::invalid_argument(std::string(name) + " needs integers with n >= 0");
        }
    }

    void register_builtins(MathParser::LookupTable& lookup)
    {
        // Constants
        lookup.set("pi", 3.14159265358979323846);
        lookup.set("e", 2.71828182845904523536);
        lookup.set("tau", 6.28318530717958647692);
        lookup.set("inf", std::numeric_limits<double>::infinity());

        // Logarithms & powers. Lambdas, because taking the address of a
        // standard library function is not guaranteed to work.
        bind_unary(lookup, "ln", [](double x) { return std::log(x); });
        bind_unary(lookup, "lg", [](double x) { return std::log10(x); });
        bind_unary(lookup, "exp", [](double x) { return std::exp(x); });
        bind_unary(lookup, "sqrt", [](double x) { return std::sqrt(x); });
        bind_unary(lookup, "cbrt", [](double x) { return std::cbrt(x); });

        lookup.set_function("pow", [](const double* args, std::size_t count) {
            require_args(count, 2, "pow");
            return std::pow(args[0], args[1]);
        });
        lookup.set_function("log", [](const double* args, std::size_t count) {
            if (count == 1) return std::log(args[0]);
            if (count != 2)
                throw std::invalid_argument("log expects 1 or 2 argument(s)");
            if (args[0] <= 0.0 || args[0] == 1.0)
                throw std::domain_error("log: base must be positive and not 1");
            return std::log(args[1]) / std::log(args[0]);
        });
        lookup.set_function("inverse", [](const double* args, std::size_t count) {
            require_args(count, 1, "inverse");
            if (args[0] == 0.0) throw std::domain_error("division by zero");
            return 1.0 / args[0];
        });

        // Factorial & combinatorics
        lookup.set_function("fact", [](const double* args, std::size_t count) {
            require_args(count, 1, "fact");
            double result = 0.0;
            if (math_factorial(args[0], &result) != MATH_STATUS_OK)
                throw std::domain_error("fact: undefined or too large");
            return result;
        });
        lookup.set_function("nCr", [](const double* args, std::size_t count) {
            require_args(count, 2, "nCr");
            require_integers(args, "nCr");
            const double n = args[0];
            if (args[1] < 0.0 || args[1] > n) return 0.0;

            // Multiply term by term so nCr(200, 2) does not go through 200!.
            const double k = std::min(args[1], n - args[1]);
            double result = 1.0;
            for (double i = 1.0; i <= k && std::isfinite(result); ++i)
                result = result * (n - k + i) / i;
            return std::round(result);
        });
        lookup.set_function("nPr", [](const double* args, std::size_t count) {
            require_args(count, 2, "nPr");
            require_integers(args, "nPr");
            const double n = args[0];
            const double k = args[1];
            if (k < 0.0 || k > n) return 0.0;

            double result = 1.0;
            for (double i = 0.0; i < k && std::isfinite(result); ++i)
                result *= n - i;
            return result;
        });

        // Fraction: frac(numerator, denominator)
        lookup.set_function("frac", [](const double* args, std::size_t count) {
            require_args(count, 2, "frac");
            if (args[1] == 0.0)
                throw std::domain_error("division by zero");
            return args[0] / args[1];
        });

        // Utility
        bind_unary(lookup, "abs", [](double x) { return std::fabs(x); });
        bind_unary(lookup, "floor", [](double x) { return std::floor(x); });
        bind_unary(lookup, "ceil", [](double x) { return std::ceil(x); });
        bind_unary(lookup, "round", [](double x) { return std::round(x); });

        lookup.set_function("mod", [](const double* args, std::size_t count) {
            require_args(count, 2, "mod");
            if (args[1] == 0.0) throw std::domain_error("division by zero");
            return std::fmod(args[0], args[1]);
        });
        lookup.set_function("min", [](const double* args, std::size_t count) {
            if (count == 0) throw std::invalid_argument("min expects at least 1 argument");
            return *std::min_element(args, args + count);
        });
        lookup.set_function("max", [](const double* args, std::size_t count) {
            if (count == 0) throw std::invalid_argument("max expects at least 1 argument");
            return *std::max_element(args, args + count);
        });
        lookup.set_function("clamp", [](const double* args, std::size_t count) {
            require_args(count, 3, "clamp");
            if (args[1] > args[2])
                throw std::invalid_argument("clamp: low bound exceeds high bound");
            return std::clamp(args[0], args[1], args[2]);
        });

        // Trigonometric
        bind_unary(lookup, "sin", [](double x) { return std::sin(x); });
        bind_unary(lookup, "cos", [](double x) { return std::cos(x); });
        bind_unary(lookup, "tan", [](double x) { return std::tan(x); });
        bind_unary(lookup, "asin", [](double x) { return std::asin(x); });
        bind_unary(lookup, "acos", [](double x) { return std::acos(x); });
        bind_unary(lookup, "atan", [](double x) { return std::atan(x); });

        // Hyperbolic
        bind_unary(lookup, "sinh", [](double x) { return std::sinh(x); });
        bind_unary(lookup, "cosh", [](double x) { return std::cosh(x); });
        bind_unary(lookup, "tanh", [](double x) { return std::tanh(x); });
        bind_unary(lookup, "asinh", [](double x) { return std::asinh(x); });
        bind_unary(lookup, "acosh", [](double x) { return std::acosh(x); });
        bind_unary(lookup, "atanh", [](double x) { return std::atanh(x); });

        lookup.lock(); // users cannot overwrite any of the above
    }
}
