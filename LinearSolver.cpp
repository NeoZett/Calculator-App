// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#include "LinearSolver.hpp"

#include <calculus/mathequations.hpp>

#include <stdexcept>
#include <utility>

namespace Calculator
{
    void Linear::add(const Linear& other, double sign)
    {
        for (const auto& [name, value] : other.coeffs)
            coeffs[name] += sign * value;
        constant += sign * other.constant;
    }

    void Linear::scale(double factor)
    {
        for (auto& term : coeffs)
            term.second *= factor;
        constant *= factor;
    }

    Linear to_linear(const math_program_t& program, std::size_t index,
                     MathParser::LookupTable& constants)
    {
        const math_node_t& node = program.nodes[index];
        Linear result;

        switch (node.type)
        {
        case MATH_NODE_NUMBER:
            result.constant = node.number;
            return result;

        case MATH_NODE_NAME:
        {
            const std::string name = math_program_name(&program, &node);
            if (constants.is_locked(name))
                result.constant = MathParser::evaluate(name, constants);
            else
                result.coeffs[name] = 1.0;
            return result;
        }

        case MATH_NODE_NEGATE:
            result = to_linear(program, node.first_child, constants);
            result.scale(-1.0);
            return result;

        case MATH_NODE_ADD:
        case MATH_NODE_SUBTRACT:
        case MATH_NODE_MULTIPLY:
        case MATH_NODE_DIVIDE:
        {
            Linear left = to_linear(program, node.first_child, constants);
            Linear right = to_linear(program,
                program.nodes[node.first_child].next_sibling, constants);

            if (node.type == MATH_NODE_ADD || node.type == MATH_NODE_SUBTRACT)
            {
                left.add(right, node.type == MATH_NODE_ADD ? 1.0 : -1.0);
                return left;
            }
            if (node.type == MATH_NODE_DIVIDE)
            {
                if (!right.coeffs.empty())
                    throw std::invalid_argument("not linear: unknown in a denominator");
                if (right.constant == 0.0)
                    throw std::invalid_argument("division by zero");
                left.scale(1.0 / right.constant);
                return left;
            }
            if (left.coeffs.empty())
                std::swap(left, right);
            if (!right.coeffs.empty())
                throw std::invalid_argument("not linear: unknowns multiplied together");
            left.scale(right.constant);
            return left;
        }

        default: // calls, powers and factorials must be constant
        {
            math_error_t error{};
            math_eval_t eval;
            math_eval_init(&eval, constants.native_lookup(), &error);
            if (math_eval_node(&eval, &program, index, nullptr, &result.constant)
                != MATH_STATUS_OK)
                throw std::invalid_argument(std::string("not a linear term: ") + error.message);
            return result;
        }
        }
    }

    Linear parse_equation(const std::string& line, MathParser::LookupTable& constants)
    {
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos || line.find('=', eq + 1) != std::string::npos)
            throw std::invalid_argument("an equation needs exactly one '='");

        const MathParser::Program lhs(line.substr(0, eq));
        const MathParser::Program rhs(line.substr(eq + 1));

        Linear result = to_linear(lhs.native_handle(), lhs.native_handle().root, constants);
        result.add(to_linear(rhs.native_handle(), rhs.native_handle().root, constants), -1.0);
        return result;
    }

    std::map<std::string, double> solve_linear_system(const std::vector<Linear>& equations)
    {
        std::map<std::string, std::size_t> var_index;
        for (const Linear& equation : equations)
        {
            for (const auto& term : equation.coeffs)
                var_index.emplace(term.first, var_index.size());
        }

        const std::size_t n = var_index.size();
        if (n == 0 || equations.size() != n)
        {
            throw std::invalid_argument("system must have as many equations as variables ("
                + std::to_string(equations.size()) + " equation(s), "
                + std::to_string(n) + " variable(s))");
        }

        MathEquations::Solver solver(n);
        for (const Linear& equation : equations)
        {
            std::vector<double> row(n, 0.0);
            for (const auto& [name, coeff] : equation.coeffs)
                row[var_index[name]] = coeff;

            if (!solver.add_equation(row, -equation.constant))
                throw std::runtime_error("equation has a non-finite coefficient");
        }

        std::vector<double> solved;
        if (!solver.solve_gaussian(solved))
            throw std::runtime_error("no unique solution (equations conflict or repeat)");

        std::map<std::string, double> result;
        for (const auto& [name, index] : var_index)
            result[name] = solved[index];
        return result;
    }
}
