// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef MATHEQUATIONS_HPP
#define MATHEQUATIONS_HPP

#include <calculus/mathequations.h>

#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

namespace MathEquations
{
    namespace Matrix
    {
        inline size_t order_from_count(
            const size_t value_count) noexcept
        {
            return ::matrix_order_from_count(value_count);
        }

        inline bool is_valid(
            const size_t order) noexcept
        {
            return ::matrix_size_valid(order);
        }

        inline double determinant_inplace(
            double* matrix,
            const size_t order) noexcept
        {
            if (!matrix || !is_valid(order))
                return NAN;

            return ::matrix_determinant_inplace(matrix, order);
        }

        inline double determinant(
            const double* values,
            const size_t order) noexcept
        {
            return ::matrix_determinant(values, order);
        }

        inline double determinant(
            const std::vector<double>& values,
            const size_t order) noexcept
        {
            // Validate first so that order * order cannot overflow.
            if (!is_valid(order) ||
                values.size() != order * order)
                return NAN;

            return determinant(values.data(), order);
        }
    }

    class Solver
    {
    public:
        class Equation
        {
        private:
            std::vector<double> coefficients_;
            double result_ = 0.0;

        public:

            Equation() = default;

            explicit Equation(
                const double* coefficients,
                const size_t coefficient_count,
                const double result)
                : result_(result)
            {
                if (!coefficients && coefficient_count != 0)
                    throw std::invalid_argument(
                        "Invalid equation coefficients");

                if (coefficient_count != 0)
                {
                    coefficients_.assign(
                        coefficients,
                        coefficients + coefficient_count);
                }
            }

            explicit Equation(
                const std::vector<double>& coefficients,
                const double result)
                : coefficients_(coefficients),
                result_(result)
            {
            }

            explicit Equation(
                std::vector<double>&& coefficients,
                const double result)
                : coefficients_(std::move(coefficients)),
                result_(result)
            {
            }

            const double* coefficients() const noexcept
            {
                return coefficients_.data();
            }

            size_t coefficient_count() const noexcept
            {
                return coefficients_.size();
            }

            const std::vector<double>& get_coefficients() const noexcept
            {
                return coefficients_;
            }

            void set_coefficients(
                const std::vector<double>& values)
            {
                coefficients_ = values;
            }

            void set_coefficients(
                std::vector<double>&& values) noexcept
            {
                coefficients_ = std::move(values);
            }

            double result() const noexcept
            {
                return result_;
            }

            void set_result(const double value) noexcept
            {
                result_ = value;
            }

            equation_t get_handle() const noexcept
            {
                return
                {
                    coefficients_.data(),
                    coefficients_.size(),
                    result_
                };
            }
        };


    private:
        solver_t handle_{};

    public:
        explicit Solver(const size_t variable_count)
        {
            if (!::solver_init(&handle_, variable_count))
            {
                throw std::runtime_error(
                    "Could not initialize MathEq solver");
            }
        }

        ~Solver() noexcept
        {
            ::solver_destroy(&handle_);
        }

        Solver(const Solver&) = delete;

        Solver& operator=(const Solver&) = delete;

        Solver(Solver&& other) noexcept
            : handle_(other.handle_)
        {
            other.handle_ = {};
        }

        Solver& operator=(Solver&& other) noexcept
        {
            if (this != &other)
            {
                ::solver_destroy(&handle_);

                handle_ = other.handle_;

                other.handle_ = {};
            }

            return *this;
        }

        size_t variable_count() const noexcept
        {
            return handle_.variable_count;
        }

        size_t equation_count() const noexcept
        {
            return handle_.equation_count;
        }

        size_t remaining_equations() const noexcept
        {
            return variable_count() - equation_count();
        }

        bool is_initialized() const noexcept
        {
            return ::solver_is_initialized(&handle_);
        }

        bool is_valid() const noexcept
        {
            return ::solver_is_valid(&handle_);
        }

        bool is_complete() const noexcept
        {
            return is_valid();
        }

        void clear() noexcept
        {
            ::solver_clear(&handle_);
        }

        bool add_equation(
            const equation_t& equation) noexcept
        {
            return ::solver_add_equation(
                &handle_,
                &equation);
        }

        bool add_equation(
            const Equation& equation) noexcept
        {
            const equation_t handle = equation.get_handle();

            return add_equation(handle);
        }

        bool add_equation(
            const double* coefficients,
            const size_t coefficient_count,
            const double result) noexcept
        {
            const equation_t equation =
            {
                coefficients,
                coefficient_count,
                result
            };

            return add_equation(equation);
        }

        bool add_equation(
            const std::vector<double>& coefficients,
            const double result) noexcept
        {
            return add_equation(
                coefficients.data(),
                coefficients.size(),
                result);
        }

        bool solve_cramer(
            double* solution) const noexcept
        {
            return ::solver_solve_cramer(
                &handle_,
                solution);
        }

        bool solve_cramer(
            std::vector<double>& solution) const
        {
            if (solution.size() != variable_count())
                solution.resize(variable_count());

            return solve_cramer(solution.data());
        }

        std::vector<double> solve_cramer() const
        {
            std::vector<double> solution(variable_count());

            if (!solve_cramer(solution.data()))
            {
                throw std::runtime_error(
                    "Cramer's rule could not solve the system");
            }

            return solution;
        }

        bool solve_gaussian(
            double* solution) const noexcept
        {
            return ::solver_solve_gaussian(
                &handle_,
                solution);
        }

        bool solve_gaussian(
            std::vector<double>& solution) const
        {
            if (solution.size() != variable_count())
                solution.resize(variable_count());

            return solve_gaussian(solution.data());
        }

        std::vector<double> solve_gaussian() const
        {
            std::vector<double> solution(variable_count());

            if (!solve_gaussian(solution.data()))
            {
                throw std::runtime_error(
                    "Gaussian elimination could not solve the system");
            }

            return solution;
        }

        const solver_t& native_handle() const noexcept
        {
            return handle_;
        }
    };

}

#endif // MATHEQUATIONS_HPP
