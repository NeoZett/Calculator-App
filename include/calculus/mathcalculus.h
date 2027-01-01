// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef MATHCALCULUS_H
#define MATHCALCULUS_H

/*
 * Numerical methods over a plain callback. No parser knowledge lives here.
 *
 * A callback returns MATH_STATUS_OK on success, MATH_STATUS_INVALID when the
 * function is undefined at x (the method may work around it), or
 * MATH_STATUS_ERROR to abort immediately.
 */

#include <calculus/mathlexer.h>

#include <float.h>
#include <math.h>
#include <stdlib.h>

#if defined(__cplusplus)
extern "C" {
#endif

typedef math_status_t (*math_real_fn)(void* context, double x, double* y);

typedef enum
{
    MATH_CALC_OK = 0,
    MATH_CALC_ABORTED,          /* the callback returned MATH_STATUS_ERROR */
    MATH_CALC_UNDEFINED,        /* function undefined where it is needed */
    MATH_CALC_NO_CONVERGENCE,
    MATH_CALC_NO_LIMIT,         /* the two sides disagree */
    MATH_CALC_NOT_SMOOTH,       /* corner or jump: no derivative */
    MATH_CALC_FLAT              /* Newton's method hit a zero slope */
} math_calc_status_t;

static inline const char* math_calc_message(math_calc_status_t status)
{
    switch (status)
    {
        case MATH_CALC_OK:             return "ok";
        case MATH_CALC_ABORTED:        return "evaluation aborted";
        case MATH_CALC_UNDEFINED:      return "expression is undefined there";
        case MATH_CALC_NO_CONVERGENCE: return "did not converge";
        case MATH_CALC_NO_LIMIT:       return "limit does not exist";
        case MATH_CALC_NOT_SMOOTH:     return "not differentiable at that point";
        case MATH_CALC_FLAT:           return "slope is zero; try a different guess";
        default:                       return "unknown error";
    }
}

/* ---------------------------------------------------------------- limits -- */

#define MATH_LIMIT_SAMPLES 16
#define MATH_LIMIT_ORDER 6

/*
 * One-sided limit. Samples x = target + direction*h (or x = direction/h when
 * the target is infinite) for h shrinking by 4, then Richardson-extrapolates
 * to h = 0. The result may be +/-infinity.
 */
static inline math_calc_status_t math_calc_side_limit(
    math_real_fn f, void* context,
    double target, double direction, double* result)
{
    const bool at_infinity = isinf(target) != 0;
    double h = at_infinity ? 0.1 : 0.01 * fmax(1.0, fabs(target));
    double samples[MATH_LIMIT_SAMPLES];
    int count = 0;

    for (int k = 0; k < MATH_LIMIT_SAMPLES; ++k, h /= 4.0)
    {
        const double x = at_infinity
            ? (target > 0.0 ? 1.0 : -1.0) / h
            : target + direction * h;
        double y = 0.0;
        const math_status_t status = f(context, x, &y);

        if (status == MATH_STATUS_ERROR)
            return MATH_CALC_ABORTED;

        if (status != MATH_STATUS_OK || isnan(y))
            count = 0;              /* only a run that reaches the target counts */
        else
            samples[count++] = y;
    }

    if (count < 6)
        return MATH_CALC_UNDEFINED;

    /* Divergence: magnitude keeps growing and the steps are not dying out. */
    bool diverging = true;
    for (int i = count - 5; i < count && diverging; ++i)
    {
        if (isinf(samples[i]))
            continue;
        const double step = fabs(samples[i] - samples[i - 1]);
        const double previous = fabs(samples[i - 1] - samples[i - 2]);
        diverging = fabs(samples[i]) > fabs(samples[i - 1]) &&
                    (samples[i] > 0.0) == (samples[i - 1] > 0.0) &&
                    step >= 0.9 * previous;
    }

    if (diverging)
    {
        *result = samples[count - 1] > 0.0 ? (double)INFINITY : -(double)INFINITY;
        return MATH_CALC_OK;
    }

    double table[MATH_LIMIT_SAMPLES][MATH_LIMIT_ORDER];
    double best = samples[0];
    double best_error = DBL_MAX;

    table[0][0] = samples[0];

    for (int i = 1; i < count; ++i)
    {
        table[i][0] = samples[i];
        double factor = 4.0;
        const int order = i < MATH_LIMIT_ORDER - 1 ? i : MATH_LIMIT_ORDER - 1;

        for (int j = 1; j <= order; ++j, factor *= 4.0)
        {
            table[i][j] = table[i][j - 1] +
                (table[i][j - 1] - table[i - 1][j - 1]) / (factor - 1.0);

            const double error = fmax(fabs(table[i][j] - table[i][j - 1]),
                                      fabs(table[i][j] - table[i - 1][j - 1]));
            if (error < best_error)
            {
                best_error = error;
                best = table[i][j];
            }
        }

        const double scale = fmax(1.0, fabs(best));

        if (best_error <= 1e-12 * scale)
            break;

        /* Stop before rounding noise at tiny h can fake a result. */
        if (best_error <= 1e-6 * scale &&
            fabs(table[i][order] - table[i - 1][order < i ? order : i - 1]) >= 2.0 * best_error)
            break;
    }

    if (best_error <= 1e-6 * fmax(1.0, fabs(best)))
    {
        *result = fabs(best) < 1e-9 ? 0.0 : best;
        return MATH_CALC_OK;
    }

    /*
     * Aitken's delta-squared handles geometric convergence in fractional powers,
     * e.g. sqrt(x) -> 0, which the integer-power table above cannot.
     */
    double aitken[2];
    bool usable = true;
    for (int i = 0; i < 2; ++i)
    {
        const double a = samples[count - 3 - i];
        const double b = samples[count - 2 - i];
        const double c = samples[count - 1 - i];
        const double ratio = (c - b) / (b - a);

        usable = usable && ratio > 0.0 && ratio < 0.9;
        aitken[i] = usable ? c + (c - b) * ratio / (1.0 - ratio) : 0.0;
    }

    if (usable && fabs(aitken[0] - aitken[1]) <= 1e-6 * fmax(1.0, fabs(aitken[0])))
    {
        *result = fabs(aitken[0]) < 1e-9 ? 0.0 : aitken[0];
        return MATH_CALC_OK;
    }

    /* Fallback for oscillating-but-convergent cases such as x*sin(1/x). */
    const double last = samples[count - 1];
    for (int i = count - 5; i < count; ++i)
    {
        if (!(fabs(samples[i] - last) <= 1e-6 * fmax(1.0, fabs(last))))
            return MATH_CALC_NO_CONVERGENCE;
    }

    *result = fabs(last) < 1e-6 ? 0.0 : last;
    return MATH_CALC_OK;
}

/*
 * Two-sided limit (one-sided at infinity, or when the function exists on only
 * one side; `one_sided` is then set). On MATH_CALC_NO_LIMIT, `left` and
 * `right` hold the two differing values.
 */
static inline math_calc_status_t math_calc_limit(
    math_real_fn f, void* context, double target,
    double* result, double* left, double* right, bool* one_sided)
{
    double lo = 0.0;
    double hi = 0.0;

    *one_sided = false;

    if (isnan(target))
        return MATH_CALC_UNDEFINED;

    if (isinf(target))
        return math_calc_side_limit(f, context, target, 0.0, result);

    const math_calc_status_t below = math_calc_side_limit(f, context, target, -1.0, &lo);
    if (below == MATH_CALC_ABORTED)
        return below;

    const math_calc_status_t above = math_calc_side_limit(f, context, target, 1.0, &hi);
    if (above == MATH_CALC_ABORTED)
        return above;

    if (below == MATH_CALC_UNDEFINED || above == MATH_CALC_UNDEFINED)
    {
        if (below == above)
            return MATH_CALC_UNDEFINED;

        const bool use_above = below == MATH_CALC_UNDEFINED;
        const math_calc_status_t status = use_above ? above : below;

        if (status == MATH_CALC_OK)
        {
            *result = use_above ? hi : lo;
            *one_sided = true;
        }
        return status;
    }

    if (below != MATH_CALC_OK || above != MATH_CALC_OK)
        return MATH_CALC_NO_CONVERGENCE;

    *left = lo;
    *right = hi;

    if (lo == hi)
    {
        *result = lo;
        return MATH_CALC_OK;
    }

    if (isinf(lo) || isinf(hi) ||
        fabs(lo - hi) > 1e-5 * fmax(1.0, fmax(fabs(lo), fabs(hi))))
        return MATH_CALC_NO_LIMIT;

    *result = 0.5 * (lo + hi);
    return MATH_CALC_OK;
}

/* ------------------------------------------------------------ derivative -- */

#define MATH_DERIV_STEPS 20

/* Ridders' method: central differences extrapolated to h = 0. */
static inline math_calc_status_t math_calc_derivative(
    math_real_fn f, void* context, double x, double* result)
{
    const double scale = fmax(1.0, fabs(x));
    double center = 0.0;

    math_status_t status = f(context, x, &center);
    if (status == MATH_STATUS_ERROR)
        return MATH_CALC_ABORTED;
    if (status != MATH_STATUS_OK || !isfinite(center))
        return MATH_CALC_UNDEFINED;

    /* A corner keeps the same one-sided slope gap as h shrinks; a curve does not. */
    double gap[2] = { 0.0, 0.0 };
    for (int i = 0; i < 2; ++i)
    {
        const double h = (i == 0 ? 1e-5 : 1e-6) * scale;
        double up = 0.0;
        double down = 0.0;
        const math_status_t a = f(context, x + h, &up);
        const math_status_t b = f(context, x - h, &down);

        if (a == MATH_STATUS_ERROR || b == MATH_STATUS_ERROR)
            return MATH_CALC_ABORTED;
        if (a != MATH_STATUS_OK || b != MATH_STATUS_OK)
            return MATH_CALC_UNDEFINED;

        gap[i] = fabs((up - center) - (center - down)) / h;
    }

    double previous[MATH_DERIV_STEPS];
    double current[MATH_DERIV_STEPS];
    double h = fmax(0.05, 1e-6 * fabs(x));
    double best = 0.0;
    double best_error = DBL_MAX;
    int size = 0;

    for (int i = 0; i < MATH_DERIV_STEPS; ++i, h /= 2.0)
    {
        double up = 0.0;
        double down = 0.0;
        const math_status_t a = f(context, x + h, &up);
        const math_status_t b = f(context, x - h, &down);

        if (a == MATH_STATUS_ERROR || b == MATH_STATUS_ERROR)
            return MATH_CALC_ABORTED;

        if (a != MATH_STATUS_OK || b != MATH_STATUS_OK)
        {
            size = 0;               /* stepped outside the domain: shrink h */
            continue;
        }

        current[0] = (up - down) / (2.0 * h);
        double factor = 4.0;

        for (int j = 1; j <= size; ++j, factor *= 4.0)
        {
            current[j] = current[j - 1] + (current[j - 1] - previous[j - 1]) / (factor - 1.0);

            const double error = fmax(fabs(current[j] - current[j - 1]),
                                      fabs(current[j] - previous[j - 1]));
            if (error < best_error)
            {
                best_error = error;
                best = current[j];
            }
        }

        if (size > 0 && fabs(current[size] - previous[size - 1]) >= 2.0 * best_error &&
            best_error <= 1e-7 * fmax(1.0, fabs(best)))
            break;

        ++size;
        for (int j = 0; j < size; ++j)
            previous[j] = current[j];

        if (best_error <= 1e-13 * fmax(1.0, fabs(best)))
            break;
    }

    if (gap[0] > 1e-3 * fmax(1.0, fabs(best)) && gap[1] > 0.5 * gap[0])
        return MATH_CALC_NOT_SMOOTH;

    if (!isfinite(best) || best_error > 1e-4 * fmax(1.0, fabs(best)))
        return MATH_CALC_NO_CONVERGENCE;

    *result = fabs(best) < 1e-10 ? 0.0 : best;
    return MATH_CALC_OK;
}

/* -------------------------------------------------------------- integral -- */

#define MATH_QUAD_INTERVALS 400

typedef struct
{
    double a;
    double b;
    double value;
    double error;
    double magnitude;       /* integral of |f|, to size the rounding floor */
} math_quad_interval_t;

/* Maps an infinite range onto a finite one. */
typedef struct
{
    math_real_fn f;
    void* context;
    double a;
    double b;
    int kind;               /* 0 finite, 1 [a, inf), 2 (-inf, b], 3 whole line */
} math_quad_map_t;

static inline math_status_t math_quad_sample(
    const math_quad_map_t* map, double t, double* y)
{
    double x = t;
    double weight = 1.0;

    if (map->kind == 1)
    {
        x = map->a + t / (1.0 - t);
        weight = 1.0 / ((1.0 - t) * (1.0 - t));
    }
    else if (map->kind == 2)
    {
        x = map->b - (1.0 - t) / t;
        weight = 1.0 / (t * t);
    }
    else if (map->kind == 3)
    {
        const double d = 1.0 - t * t;
        x = t / d;
        weight = (1.0 + t * t) / (d * d);
    }

    double value = 0.0;
    const math_status_t status = map->f(map->context, x, &value);

    if (status != MATH_STATUS_OK)
        return status;

    *y = value * weight;
    return isfinite(*y) ? MATH_STATUS_OK : MATH_STATUS_INVALID;
}

/* 7-point Gauss / 15-point Kronrod. Never evaluates the interval endpoints. */
static inline math_status_t math_quad_rule(
    const math_quad_map_t* map, math_quad_interval_t* interval)
{
    static const double nodes[8] = {
        0.991455371120812639206854697526329, 0.949107912342758524526189684047851,
        0.864864423359769072789712788640926, 0.741531185599394439863864773280788,
        0.586087235467691130294144845693013, 0.405845151377397166906606412076961,
        0.207784955007898467600689403773245, 0.0 };
    static const double kronrod[8] = {
        0.022935322010529224963732008058970, 0.063092092629978553290700663189204,
        0.104790010322250183839876322541518, 0.140653259715525918745189590510238,
        0.169004726639267902826583426598550, 0.190350578064785409913256402421014,
        0.204432940075298892414161999234649, 0.209482141084727828012999174891714 };
    static const double gauss[4] = {
        0.129484966168869693270611432679082, 0.279705391489276667901467771423780,
        0.381830050505118944950369775488975, 0.417959183673469387755102040816327 };

    const double mid = 0.5 * (interval->a + interval->b);
    const double half = 0.5 * (interval->b - interval->a);
    double center = 0.0;

    math_status_t status = math_quad_sample(map, mid, &center);
    if (status != MATH_STATUS_OK)
        return status;

    double k = kronrod[7] * center;
    double g = gauss[3] * center;
    double m = kronrod[7] * fabs(center);

    for (int i = 0; i < 7; ++i)
    {
        double lo = 0.0;
        double hi = 0.0;

        status = math_quad_sample(map, mid - half * nodes[i], &lo);
        if (status != MATH_STATUS_OK)
            return status;

        status = math_quad_sample(map, mid + half * nodes[i], &hi);
        if (status != MATH_STATUS_OK)
            return status;

        k += kronrod[i] * (lo + hi);
        m += kronrod[i] * (fabs(lo) + fabs(hi));

        if (i % 2 == 1)
            g += gauss[i / 2] * (lo + hi);
    }

    interval->value = k * half;
    interval->error = fabs((k - g) * half);
    interval->magnitude = m * fabs(half);
    return MATH_STATUS_OK;
}

/* Adaptive quadrature: repeatedly bisect the interval with the largest error. */
static inline math_calc_status_t math_calc_integral(
    math_real_fn f, void* context, double a, double b, double* result)
{
    if (isnan(a) || isnan(b))
        return MATH_CALC_UNDEFINED;

    if (a == b)
    {
        *result = 0.0;
        return MATH_CALC_OK;
    }

    const double sign = a < b ? 1.0 : -1.0;
    if (a > b)
    {
        const double t = a;
        a = b;
        b = t;
    }

    math_quad_map_t map;
    map.f = f;
    map.context = context;
    map.a = a;
    map.b = b;
    map.kind = isinf(a) ? (isinf(b) ? 3 : 2) : (isinf(b) ? 1 : 0);

    math_quad_interval_t* list = (math_quad_interval_t*)malloc(
        MATH_QUAD_INTERVALS * sizeof(*list));
    if (!list)
        return MATH_CALC_ABORTED;

    list[0].a = map.kind == 0 ? a : (map.kind == 3 ? -1.0 : 0.0);
    list[0].b = map.kind == 0 ? b : 1.0;

    math_calc_status_t outcome = MATH_CALC_NO_CONVERGENCE;
    math_status_t status = math_quad_rule(&map, &list[0]);
    size_t count = 1;

    while (status == MATH_STATUS_OK)
    {
        double total = 0.0;
        double error = 0.0;
        double magnitude = 0.0;
        size_t worst = 0;

        for (size_t i = 0; i < count; ++i)
        {
            total += list[i].value;
            error += list[i].error;
            magnitude += list[i].magnitude;
            if (list[i].error > list[worst].error)
                worst = i;
        }

        const double target = fmax(1e-12, fmax(1e-10 * fabs(total), 1e-13 * magnitude));
        const bool exhausted = count >= MATH_QUAD_INTERVALS;

        /* Nested integrals carry inner noise, so accept a looser bound at the cap. */
        if (error <= target || (exhausted && error <= 1e-6 * fmax(1.0, fabs(total))))
        {
            *result = sign * total;
            outcome = MATH_CALC_OK;
            break;
        }

        const double lo = list[worst].a;
        const double hi = list[worst].b;
        const double mid = 0.5 * (lo + hi);

        if (exhausted || !(lo < mid && mid < hi))
            break;

        list[worst].b = mid;
        list[count].a = mid;
        list[count].b = hi;

        status = math_quad_rule(&map, &list[worst]);
        if (status == MATH_STATUS_OK)
            status = math_quad_rule(&map, &list[count]);
        ++count;
    }

    free(list);

    if (status == MATH_STATUS_ERROR)
        return MATH_CALC_ABORTED;
    if (status != MATH_STATUS_OK)
        return MATH_CALC_UNDEFINED;
    return outcome;
}

/* ----------------------------------------------------------------- roots -- */

/* Damped Newton's method. */
static inline math_calc_status_t math_calc_root(
    math_real_fn f, void* context, double x, double* result)
{
    double fx = 0.0;
    math_status_t status = f(context, x, &fx);

    for (int iteration = 0; iteration < 200; ++iteration)
    {
        if (status == MATH_STATUS_ERROR)
            return MATH_CALC_ABORTED;
        if (status != MATH_STATUS_OK)
            return MATH_CALC_UNDEFINED;

        if (fx == 0.0)
        {
            *result = x;
            return MATH_CALC_OK;
        }

        const double h = 1e-7 * fmax(1.0, fabs(x));
        double up = 0.0;
        double down = 0.0;
        const math_status_t a = f(context, x + h, &up);
        const math_status_t b = f(context, x - h, &down);

        if (a == MATH_STATUS_ERROR || b == MATH_STATUS_ERROR)
            return MATH_CALC_ABORTED;

        double slope = 0.0;
        if (a == MATH_STATUS_OK && b == MATH_STATUS_OK)
            slope = (up - down) / (2.0 * h);
        else if (a == MATH_STATUS_OK)
            slope = (up - fx) / h;
        else if (b == MATH_STATUS_OK)
            slope = (fx - down) / h;

        if (slope == 0.0 || !isfinite(slope))
            return MATH_CALC_FLAT;

        double step = fx / slope;

        /* Converged only when the step is tiny. A small f(x) alone proves nothing. */
        if (fabs(step) <= 1e-12 * fmax(1.0, fabs(x)))
        {
            if (fabs(fx) > 1e-6)
                return MATH_CALC_NO_CONVERGENCE;
            *result = fabs(x - step) < 1e-11 ? 0.0 : x - step;
            return MATH_CALC_OK;
        }

        /* Halve the step while it leaves the domain. */
        double next = x - step;
        double f_next = 0.0;
        status = f(context, next, &f_next);

        for (int i = 0; i < 40 && status == MATH_STATUS_INVALID; ++i)
        {
            step *= 0.5;
            next = x - step;
            status = f(context, next, &f_next);
        }

        x = next;
        fx = f_next;
    }

    return MATH_CALC_NO_CONVERGENCE;
}

#if defined(__cplusplus)
}
#endif

#endif /* MATHCALCULUS_H */
