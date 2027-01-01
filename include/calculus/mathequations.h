// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef MATHEQUATIONS_H
#define MATHEQUATIONS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include <limits.h>

#if defined(__cplusplus)
extern "C" {
#endif

    static inline size_t matrix_order_from_count(
        const size_t value_count)
    {
        size_t order = (size_t)sqrt((double)value_count);

        while (order > 0 && order > value_count / order)
            --order;

        while (order < value_count / (order + 1))
            ++order;

        return order * order == value_count ? order : 0;
    }

    static inline bool matrix_size_valid(
        const size_t order)
    {
        return order != 0 &&
            order <= SIZE_MAX / order &&
            order * order <= SIZE_MAX / sizeof(double);
    }

    static inline double matrix_determinant_inplace(
        double* matrix,
        const size_t order)
    {
        double determinant = 1.0;

        for (size_t col = 0; col < order; ++col)
        {
            const size_t offset = col * order;

            // Find the largest pivot.
            size_t pivot = col;
            double pivot_abs = fabs(matrix[offset + col]);

            for (size_t row = col + 1; row < order; ++row)
            {
                const double candidate =
                    fabs(matrix[row * order + col]);

                if (candidate > pivot_abs)
                {
                    pivot = row;
                    pivot_abs = candidate;
                }
            }

            // Singular matrix.
            if (pivot_abs == 0.0)
                return 0.0;

            // Swap rows.
            if (pivot != col)
            {
                const size_t pivot_offset = pivot * order;

                for (size_t i = 0; i < order; ++i)
                {
                    const double temp = matrix[offset + i];

                    matrix[offset + i] = matrix[pivot_offset + i];
                    matrix[pivot_offset + i] = temp;
                }

                determinant = -determinant;
            }

            const double divisor = matrix[offset + col];

            determinant *= divisor;

            if (!isfinite(determinant))
                return determinant;

            // Eliminate entries below the pivot.
            for (size_t row = col + 1; row < order; ++row)
            {
                const size_t row_offset = row * order;

                const double factor =
                    matrix[row_offset + col] / divisor;

                matrix[row_offset + col] = 0.0;

                for (size_t i = col + 1; i < order; ++i)
                {
                    matrix[row_offset + i] -=
                        factor * matrix[offset + i];
                }
            }
        }

        return determinant;
    }

    static inline double matrix_determinant(
        const double* values,
        const size_t order)
    {
        if (!values || !matrix_size_valid(order))
            return NAN;

        const size_t value_count = order * order;

        if (order == 1)
            return values[0];

        if (order == 2)
        {
            return values[0] * values[3]
                - values[1] * values[2];
        }

        double* matrix = (double*)malloc(
            value_count * sizeof(double));

        if (!matrix)
            return NAN;

        memcpy(
            matrix,
            values,
            value_count * sizeof(double));

        const double result =
            matrix_determinant_inplace(matrix, order);

        free(matrix);

        return result;
    }

    typedef struct equation
    {
        const double* coefficients;
        size_t coefficient_count;

        double result;
    }
    equation_t;

    typedef struct solver
    {
        double* coefficients;
        double* constants;

        size_t variable_count;
        size_t equation_count;
    } solver_t;

    static inline bool solver_init(
        solver_t* self,
        const size_t variable_count)
    {
        if (!self)
            return false;

        // Initialize a safe empty state.
        self->coefficients = NULL;
        self->constants = NULL;
        self->variable_count = 0;
        self->equation_count = 0;

        if (!matrix_size_valid(variable_count))
            return false;

        double* coefficients = (double*)malloc(
            variable_count * variable_count * sizeof(double));

        if (!coefficients)
            return false;

        double* constants = (double*)malloc(
            variable_count * sizeof(double));

        if (!constants)
        {
            free(coefficients);
            return false;
        }

        self->coefficients = coefficients;
        self->constants = constants;
        self->variable_count = variable_count;

        return true;
    }

    static inline void solver_clear(
        solver_t* self)
    {
        if (!self)
            return;

        self->equation_count = 0;
    }

    static inline void solver_destroy(
        solver_t* self)
    {
        if (!self)
            return;

        free(self->coefficients);
        free(self->constants);

        self->coefficients = NULL;
        self->constants = NULL;

        self->variable_count = 0;
        self->equation_count = 0;
    }

    static inline bool solver_is_initialized(
        const solver_t* self)
    {
        return self &&
            self->coefficients &&
            self->constants &&
            self->variable_count != 0;
    }

    static inline bool solver_is_valid(
        const solver_t* self)
    {
        if (!solver_is_initialized(self))
            return false;

        if (self->equation_count != self->variable_count)
            return false;

        for (size_t row = 0; row < self->equation_count; ++row)
        {
            if (!isfinite(self->constants[row]))
                return false;

            const size_t offset = row * self->variable_count;

            for (size_t col = 0; col < self->variable_count; ++col)
            {
                if (!isfinite(self->coefficients[offset + col]))
                    return false;
            }
        }

        return true;
    }

    static inline bool solver_add_equation(
        solver_t* self,
        const equation_t* equation)
    {
        if (!solver_is_initialized(self) || !equation)
            return false;

        if (self->equation_count >= self->variable_count)
            return false;

        if (!equation->coefficients ||
            equation->coefficient_count != self->variable_count ||
            !isfinite(equation->result))
            return false;

        for (size_t i = 0; i < equation->coefficient_count; ++i)
        {
            if (!isfinite(equation->coefficients[i]))
                return false;
        }

        const size_t offset =
            self->equation_count * self->variable_count;

        memcpy(
            self->coefficients + offset,
            equation->coefficients,
            self->variable_count * sizeof(double));

        self->constants[self->equation_count] = equation->result;

        ++self->equation_count;

        return true;
    }

    static inline bool solver_solve_gaussian(
        const solver_t* self,
        double* solution);

    static inline bool solver_solve_cramer(
        const solver_t* self,
        double* solution)
    {
        if (!solver_is_valid(self) || !solution)
            return false;

        const size_t order = self->variable_count;

        // Rounding leaves a tiny nonzero determinant for many singular
        // matrices, so let elimination decide whether a unique solution exists.
        double* probe = (double*)malloc(order * sizeof(double));

        if (!probe)
            return false;

        const bool solvable = solver_solve_gaussian(self, probe);
        free(probe);

        if (!solvable)
            return false;

        const size_t value_count = order * order;
        const size_t matrix_bytes = value_count * sizeof(double);

        double* matrix = (double*)malloc(matrix_bytes);

        if (!matrix)
            return false;

        // Calculate the original determinant.
        memcpy(matrix, self->coefficients, matrix_bytes);

        const double determinant =
            matrix_determinant_inplace(matrix, order);

        if (!isfinite(determinant) || determinant == 0.0)
        {
            free(matrix);
            return false;
        }

        double* result = (double*)malloc(order * sizeof(double));

        if (!result)
        {
            free(matrix);
            return false;
        }

        // Replace each column with the constants vector.
        for (size_t col = 0; col < order; ++col)
        {
            memcpy(matrix, self->coefficients, matrix_bytes);

            for (size_t row = 0; row < order; ++row)
            {
                matrix[row * order + col] = self->constants[row];
            }

            const double replaced_determinant =
                matrix_determinant_inplace(matrix, order);

            result[col] = replaced_determinant / determinant;

            if (!isfinite(result[col]))
            {
                free(result);
                free(matrix);
                return false;
            }
        }

        memcpy(solution, result, order * sizeof(double));

        free(result);
        free(matrix);

        return true;
    }

    static inline bool solver_solve_gaussian(
        const solver_t* self,
        double* solution)
    {
        if (!solver_is_valid(self) || !solution)
            return false;

        const size_t order = self->variable_count;

        // Check augmented matrix allocation size.
        if (order == SIZE_MAX)
            return false;

        const size_t columns = order + 1;

        if (order > SIZE_MAX / columns)
            return false;

        const size_t value_count = order * columns;

        if (value_count > SIZE_MAX / sizeof(double))
            return false;

        // Allocate an augmented matrix.
        double* matrix = (double*)malloc(
            value_count * sizeof(double));

        if (!matrix)
            return false;

        // Temporary solution prevents partial output on failure.
        double* result = (double*)malloc(
            order * sizeof(double));

        if (!result)
        {
            free(matrix);
            return false;
        }

        double matrix_scale = 0.0;

        // Construct [A | b].
        for (size_t row = 0; row < order; ++row)
        {
            const size_t source_offset = row * order;
            const size_t target_offset = row * columns;

            for (size_t col = 0; col < order; ++col)
            {
                const double value =
                    self->coefficients[source_offset + col];

                matrix[target_offset + col] = value;

                const double magnitude = fabs(value);

                if (magnitude > matrix_scale)
                    matrix_scale = magnitude;
            }

            // The right-hand side is deliberately left out of matrix_scale:
            // large constants do not make a matrix singular.
            matrix[target_offset + order] =
                self->constants[row];
        }

        // A zero coefficient matrix has no unique solution.
        if (matrix_scale == 0.0)
        {
            free(result);
            free(matrix);
            return false;
        }

        const double tolerance =
            DBL_EPSILON * (double)order * matrix_scale;

        // Forward elimination

        for (size_t col = 0; col < order; ++col)
        {
            size_t pivot = col;

            double pivot_abs =
                fabs(matrix[col * columns + col]);

            // Find the largest pivot.
            for (size_t row = col + 1; row < order; ++row)
            {
                const double candidate =
                    fabs(matrix[row * columns + col]);

                if (candidate > pivot_abs)
                {
                    pivot = row;
                    pivot_abs = candidate;
                }
            }

            // Detect singular or numerically unstable pivots.
            if (pivot_abs <= tolerance)
            {
                free(result);
                free(matrix);
                return false;
            }

            // Swap augmented rows.
            if (pivot != col)
            {
                const size_t pivot_offset = pivot * columns;
                const size_t row_offset = col * columns;

                for (size_t i = 0; i < columns; ++i)
                {
                    const double temp = matrix[row_offset + i];

                    matrix[row_offset + i] =
                        matrix[pivot_offset + i];

                    matrix[pivot_offset + i] = temp;
                }
            }

            const size_t pivot_offset = col * columns;

            const double divisor =
                matrix[pivot_offset + col];

            // Eliminate entries below the pivot.
            for (size_t row = col + 1; row < order; ++row)
            {
                const size_t row_offset = row * columns;

                const double factor =
                    matrix[row_offset + col] / divisor;

                matrix[row_offset + col] = 0.0;

                for (size_t i = col + 1; i < columns; ++i)
                {
                    matrix[row_offset + i] -=
                        factor * matrix[pivot_offset + i];
                }
            }
        }

        // Back substitution

        for (size_t row = order; row-- > 0;)
        {
            const size_t offset = row * columns;

            double value = matrix[offset + order];

            for (size_t col = row + 1; col < order; ++col)
            {
                value -=
                    matrix[offset + col] * result[col];
            }

            const double divisor = matrix[offset + row];

            if (fabs(divisor) <= tolerance)
            {
                free(result);
                free(matrix);
                return false;
            }

            result[row] = value / divisor;

            if (!isfinite(result[row]))
            {
                free(result);
                free(matrix);
                return false;
            }
        }

        // Commit the solution.
        memcpy(
            solution,
            result,
            order * sizeof(double));

        free(result);
        free(matrix);

        return true;
    }

#if defined(__cplusplus)
}
#endif

#endif // MATHEQUATIONS_H