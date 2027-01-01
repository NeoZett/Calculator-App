// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef MATHPARSER_H
#define MATHPARSER_H

/*
 * Two stages:
 *   math_parse()     text -> expression tree (math_program_t), no name lookup
 *   math_evaluate()  tree -> number, resolving names at run time
 *
 * Grammar, loosest first:
 *   expr    := term (('+' | '-') term)*
 *   term    := unary (('*' | '/') unary | implicit-multiply power)*
 *   unary   := ('+' | '-') unary | power
 *   power   := postfix ('^' unary)?            right associative, -2^2 == -4
 *   postfix := primary '!'*                    binds tighter than '^'
 *   primary := number | name | name '(' args ')' | '(' expr ')'
 *
 * Implicit multiplication applies before a name or '(' : 2x, 2pi, 3(x+1).
 */

#include <calculus/mathlexer.h>
#include <calculus/mathcalculus.h>

#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef MATH_PARSER_MAX_NESTING
#define MATH_PARSER_MAX_NESTING 200
#endif

#ifndef MATH_EVAL_MAX_DEPTH
#define MATH_EVAL_MAX_DEPTH 1000    /* tree levels, across user function calls */
#endif

#ifndef MATH_EVAL_MAX_CALLS
#define MATH_EVAL_MAX_CALLS 64      /* nested user function calls */
#endif

#ifndef MATH_EVAL_BUDGET
#define MATH_EVAL_BUDGET 50000000ull /* node visits per top-level evaluation */
#endif

#define MATH_ERROR_CAPACITY 200
#define MATH_NO_NODE SIZE_MAX

#if defined(__cplusplus)
extern "C" {
#endif

/* ---------------------------------------------------------------- errors -- */

typedef struct
{
    char message[MATH_ERROR_CAPACITY];
} math_error_t;

/* Records a message (the first one wins) and returns `status`. */
static inline math_status_t math_fail(
    math_error_t* error, math_status_t status, const char* format, ...)
{
    if (error && !error->message[0])
    {
        va_list args;
        va_start(args, format);
        vsnprintf(error->message, sizeof(error->message), format, args);
        va_end(args);
    }
    return status;
}

/* --------------------------------------------------------------- program -- */

typedef enum
{
    MATH_NODE_NUMBER = 0,
    MATH_NODE_NAME,
    MATH_NODE_CALL,
    MATH_NODE_NEGATE,
    MATH_NODE_FACTORIAL,
    MATH_NODE_ADD,
    MATH_NODE_SUBTRACT,
    MATH_NODE_MULTIPLY,
    MATH_NODE_DIVIDE,
    MATH_NODE_POWER
} math_node_type_t;

typedef struct
{
    math_node_type_t type;
    double number;
    size_t name;            /* offset into program->names */
    size_t first_child;     /* MATH_NO_NODE if none */
    size_t next_sibling;    /* next argument, or MATH_NO_NODE */
} math_node_t;

typedef struct
{
    math_node_t* nodes;
    size_t node_count;
    size_t node_capacity;
    char* names;
    size_t names_length;
    size_t names_capacity;
    size_t root;
} math_program_t;

static inline void math_program_init(math_program_t* program)
{
    memset(program, 0, sizeof(*program));
    program->root = MATH_NO_NODE;
}

static inline void math_program_free(math_program_t* program)
{
    if (!program)
        return;
    free(program->nodes);
    free(program->names);
    math_program_init(program);
}

static inline const char* math_program_name(
    const math_program_t* program, const math_node_t* node)
{
    return program->names + node->name;
}

/* ---------------------------------------------------------------- parser -- */

typedef struct
{
    math_lexer_t lexer;
    math_token_t token;     /* current token; whitespace already skipped */
    math_program_t* program;
    math_error_t* error;
    size_t nesting;
    math_status_t status;
} math_parse_state_t;

static inline void math_parse_advance(math_parse_state_t* state)
{
    if (state->status != MATH_STATUS_OK)
        return;

    for (;;)
    {
        const math_status_t status = math_lexer_next(&state->lexer, &state->token);

        if (status == MATH_STATUS_EOF)
            return;

        if (status != MATH_STATUS_OK)
        {
            state->status = math_fail(state->error, status,
                status == MATH_STATUS_INVALID
                    ? "unexpected '%s' at column %lu"
                    : "token too long or input unreadable near '%.20s' (column %lu)",
                state->token.lexeme ? state->token.lexeme : "",
                (unsigned long)state->token.start.column);
            state->token.type = MATH_TOKEN_EOF;
            return;
        }

        if (state->token.type != MATH_TOKEN_WHITESPACE)
            return;
    }
}

static inline size_t math_parse_fail(math_parse_state_t* state, const char* what)
{
    if (state->status == MATH_STATUS_OK)
    {
        if (state->token.type == MATH_TOKEN_EOF)
            state->status = math_fail(state->error, MATH_STATUS_INVALID,
                "%s, but the input ended", what);
        else
            state->status = math_fail(state->error, MATH_STATUS_INVALID,
                "%s at column %lu (found '%.20s')", what,
                (unsigned long)state->token.start.column, state->token.lexeme);
    }
    return MATH_NO_NODE;
}

static inline size_t math_parse_node(
    math_parse_state_t* state, math_node_type_t type, size_t first_child)
{
    math_program_t* program = state->program;

    if (state->status != MATH_STATUS_OK)
        return MATH_NO_NODE;

    if (program->node_count == program->node_capacity)
    {
        const size_t capacity = program->node_capacity ? program->node_capacity * 2 : 16;
        math_node_t* nodes = (math_node_t*)realloc(program->nodes, capacity * sizeof(*nodes));

        if (!nodes)
        {
            state->status = math_fail(state->error, MATH_STATUS_ERROR, "out of memory");
            return MATH_NO_NODE;
        }
        program->nodes = nodes;
        program->node_capacity = capacity;
    }

    math_node_t* node = &program->nodes[program->node_count];
    node->type = type;
    node->number = 0.0;
    node->name = 0;
    node->first_child = first_child;
    node->next_sibling = MATH_NO_NODE;

    return program->node_count++;
}

static inline size_t math_parse_name(math_parse_state_t* state)
{
    math_program_t* program = state->program;
    const size_t needed = program->names_length + state->token.length + 1;

    if (needed > program->names_capacity)
    {
        const size_t capacity = needed * 2;
        char* names = (char*)realloc(program->names, capacity);

        if (!names)
        {
            state->status = math_fail(state->error, MATH_STATUS_ERROR, "out of memory");
            return 0;
        }
        program->names = names;
        program->names_capacity = capacity;
    }

    const size_t offset = program->names_length;
    memcpy(program->names + offset, state->token.lexeme, state->token.length + 1);
    program->names_length = needed;
    return offset;
}

static inline size_t math_parse_binary(
    math_parse_state_t* state, math_node_type_t type, size_t left, size_t right)
{
    if (left == MATH_NO_NODE || right == MATH_NO_NODE)
        return MATH_NO_NODE;

    state->program->nodes[left].next_sibling = right;
    return math_parse_node(state, type, left);
}

static inline size_t math_parse_expression(math_parse_state_t* state);
static inline size_t math_parse_unary(math_parse_state_t* state);

static inline size_t math_parse_primary(math_parse_state_t* state)
{
    if (state->token.type == MATH_TOKEN_NUMBER)
    {
        errno = 0;
        const double value = strtod(state->token.lexeme, NULL);

        if (errno == ERANGE && !(fabs(value) < 1.0))
            return math_parse_fail(state, "number is too large");

        const size_t node = math_parse_node(state, MATH_NODE_NUMBER, MATH_NO_NODE);
        if (node != MATH_NO_NODE)
            state->program->nodes[node].number = value;
        math_parse_advance(state);
        return node;
    }

    if (state->token.type == MATH_TOKEN_IDENTIFIER)
    {
        const size_t name = math_parse_name(state);
        math_parse_advance(state);

        if (state->token.type != MATH_TOKEN_LPAREN)
        {
            const size_t node = math_parse_node(state, MATH_NODE_NAME, MATH_NO_NODE);
            if (node != MATH_NO_NODE)
                state->program->nodes[node].name = name;
            return node;
        }

        math_parse_advance(state);

        size_t first = MATH_NO_NODE;
        size_t last = MATH_NO_NODE;

        while (state->token.type != MATH_TOKEN_RPAREN)
        {
            const size_t argument = math_parse_expression(state);
            if (argument == MATH_NO_NODE)
                return MATH_NO_NODE;

            if (first == MATH_NO_NODE)
                first = argument;
            else
                state->program->nodes[last].next_sibling = argument;
            last = argument;

            if (state->token.type == MATH_TOKEN_COMMA)
            {
                math_parse_advance(state);
                if (state->token.type == MATH_TOKEN_RPAREN)
                    return math_parse_fail(state, "expected an argument");
            }
            else if (state->token.type != MATH_TOKEN_RPAREN)
            {
                return math_parse_fail(state, "expected ',' or ')'");
            }
        }

        math_parse_advance(state);

        const size_t node = math_parse_node(state, MATH_NODE_CALL, first);
        if (node != MATH_NO_NODE)
            state->program->nodes[node].name = name;
        return node;
    }

    if (state->token.type == MATH_TOKEN_LPAREN)
    {
        math_parse_advance(state);
        const size_t inner = math_parse_expression(state);

        if (inner == MATH_NO_NODE)
            return MATH_NO_NODE;

        if (state->token.type != MATH_TOKEN_RPAREN)
            return math_parse_fail(state, "expected ')'");

        math_parse_advance(state);
        return inner;
    }

    return math_parse_fail(state, "expected a number, name or '('");
}

static inline size_t math_parse_power(math_parse_state_t* state)
{
    size_t node = math_parse_primary(state);

    for (size_t count = 0; state->token.type == MATH_TOKEN_FACTORIAL; ++count)
    {
        if (count >= MATH_PARSER_MAX_NESTING)
            return math_parse_fail(state, "too many '!'");
        node = math_parse_node(state, MATH_NODE_FACTORIAL, node);
        math_parse_advance(state);
    }

    if (state->token.type == MATH_TOKEN_POWER)
    {
        math_parse_advance(state);
        node = math_parse_binary(state, MATH_NODE_POWER, node, math_parse_unary(state));
    }

    return node;
}

static inline size_t math_parse_unary(math_parse_state_t* state)
{
    /* Every recursion path passes through here, so this bounds the C stack. */
    if (state->nesting >= MATH_PARSER_MAX_NESTING)
        return math_parse_fail(state, "expression is nested too deeply");

    ++state->nesting;
    size_t node;

    if (state->token.type == MATH_TOKEN_PLUS)
    {
        math_parse_advance(state);
        node = math_parse_unary(state);
    }
    else if (state->token.type == MATH_TOKEN_MINUS)
    {
        math_parse_advance(state);
        const size_t operand = math_parse_unary(state);
        node = operand == MATH_NO_NODE
            ? MATH_NO_NODE
            : math_parse_node(state, MATH_NODE_NEGATE, operand);
    }
    else
    {
        node = math_parse_power(state);
    }

    --state->nesting;
    return node;
}

static inline size_t math_parse_term(math_parse_state_t* state)
{
    size_t node = math_parse_unary(state);

    while (node != MATH_NO_NODE)
    {
        if (state->token.type == MATH_TOKEN_MULTIPLY || state->token.type == MATH_TOKEN_DIVIDE)
        {
            const math_node_type_t type = state->token.type == MATH_TOKEN_MULTIPLY
                ? MATH_NODE_MULTIPLY
                : MATH_NODE_DIVIDE;
            math_parse_advance(state);
            node = math_parse_binary(state, type, node, math_parse_unary(state));
        }
        else if (state->token.type == MATH_TOKEN_IDENTIFIER ||
                 state->token.type == MATH_TOKEN_LPAREN)
        {
            node = math_parse_binary(state, MATH_NODE_MULTIPLY, node, math_parse_power(state));
        }
        else
        {
            break;
        }
    }

    return node;
}

static inline size_t math_parse_expression(math_parse_state_t* state)
{
    size_t node = math_parse_term(state);

    while (node != MATH_NO_NODE &&
           (state->token.type == MATH_TOKEN_PLUS || state->token.type == MATH_TOKEN_MINUS))
    {
        const math_node_type_t type = state->token.type == MATH_TOKEN_PLUS
            ? MATH_NODE_ADD
            : MATH_NODE_SUBTRACT;
        math_parse_advance(state);
        node = math_parse_binary(state, type, node, math_parse_term(state));
    }

    return node;
}

/* `program` must be initialised. On failure it is left empty. */
static inline math_status_t math_parse(
    math_reader_t reader, math_program_t* program, math_error_t* error)
{
    if (!program || !reader.read)
        return math_fail(error, MATH_STATUS_ERROR, "invalid parser arguments");

    math_program_free(program);

    math_parse_state_t state;
    math_lexer_init(&state.lexer, reader, NULL, NULL);
    state.program = program;
    state.error = error;
    state.nesting = 0;
    state.status = MATH_STATUS_OK;
    state.token.type = MATH_TOKEN_EOF;

    math_parse_advance(&state);
    program->root = math_parse_expression(&state);

    if (state.status == MATH_STATUS_OK && state.token.type != MATH_TOKEN_EOF)
        math_parse_fail(&state, "expected an operator");

    if (state.status != MATH_STATUS_OK)
        math_program_free(program);

    return state.status;
}

/* ------------------------------------------------------------ evaluation -- */

typedef math_status_t (*math_function_fn)(
    void* context,
    const double* arguments,
    size_t argument_count,
    double* result,
    math_error_t* error);

typedef struct
{
    math_function_fn call;
    void* context;
} math_function_t;

typedef struct
{
    const math_program_t* body;
    const char* const* parameters;
    size_t parameter_count;
} math_user_function_t;

typedef enum
{
    MATH_SYMBOL_NONE = 0,
    MATH_SYMBOL_NUMBER,
    MATH_SYMBOL_FUNCTION,       /* native callback */
    MATH_SYMBOL_EXPRESSION      /* user-defined, e.g. f(x) = ... */
} math_symbol_type_t;

typedef struct
{
    math_symbol_type_t type;

    union
    {
        double number;
        math_function_t function;
        math_user_function_t expression;
    } value;
} math_symbol_t;

typedef math_status_t (*math_lookup_fn)(
    void* context, const char* identifier, math_symbol_t* result);

typedef struct
{
    math_lookup_fn find;
    void* context;
} math_lookup_t;

typedef struct math_scope
{
    const char* name;
    double value;
    const struct math_scope* parent;
} math_scope_t;

typedef struct
{
    math_lookup_t lookup;
    math_error_t* error;
    size_t depth;
    size_t calls;
    unsigned long long budget;
    bool allow_infinite;        /* set while probing limits */
    bool one_sided;             /* a lim() used only one side */
} math_eval_t;

static inline void math_eval_init(math_eval_t* eval, math_lookup_t lookup, math_error_t* error)
{
    memset(eval, 0, sizeof(*eval));
    eval->lookup = lookup;
    eval->error = error;
    eval->budget = MATH_EVAL_BUDGET;
}

/* lim/deriv/int/root/sum/prod bind a variable, so they cannot be plain functions. */
static inline bool math_is_binder(const char* name)
{
    static const char* const binders[] = {
        "lim", "deriv", "int", "root", "roots", "sum", "prod" };

    for (size_t i = 0; i < sizeof(binders) / sizeof(binders[0]); ++i)
    {
        if (strcmp(name, binders[i]) == 0)
            return true;
    }
    return false;
}

static inline math_status_t math_factorial(double x, double* result)
{
    if (isnan(x) || (x < 0.0 && floor(x) == x))
        return MATH_STATUS_INVALID;

    if (floor(x) == x && x <= 170.0)
    {
        double product = 1.0;
        for (int i = 2; i <= (int)x; ++i)
            product *= (double)i;
        *result = product;
        return MATH_STATUS_OK;
    }

    *result = tgamma(x + 1.0);
    return isfinite(*result) ? MATH_STATUS_OK : MATH_STATUS_INVALID;
}

static inline math_status_t math_eval_node(
    math_eval_t* eval, const math_program_t* program, size_t index,
    const math_scope_t* scope, double* out);

static inline math_status_t math_eval_check(math_eval_t* eval, double value, const char* what)
{
    if (isnan(value))
        return math_fail(eval->error, MATH_STATUS_INVALID, "%s: result is undefined", what);

    if (isinf(value) && !eval->allow_infinite)
        return math_fail(eval->error, MATH_STATUS_INVALID, "%s: result is out of range", what);

    return MATH_STATUS_OK;
}

typedef struct
{
    math_eval_t* eval;
    const math_program_t* program;
    size_t body;
    math_scope_t variable;
} math_binder_context_t;

/* Adapts an expression body to the calculus callback signature. */
static inline math_status_t math_binder_sample(void* context, double x, double* y)
{
    math_binder_context_t* binder = (math_binder_context_t*)context;

    binder->variable.value = x;

    const math_status_t status = math_eval_node(
        binder->eval, binder->program, binder->body, &binder->variable, y);

    /* A failed probe is not yet an error; the method decides. Keep the text. */
    if (status == MATH_STATUS_INVALID && binder->eval->error)
        binder->eval->error->message[0] = '\0';

    return status;
}

static inline math_status_t math_eval_binder(
    math_eval_t* eval, const math_program_t* program, const math_node_t* node,
    const char* name, const math_scope_t* scope, double* out)
{
    const bool is_sum = strcmp(name, "sum") == 0;
    const bool is_prod = strcmp(name, "prod") == 0;
    const bool is_int = strcmp(name, "int") == 0;
    const size_t expected = (is_sum || is_prod || is_int) ? 4 : 3;

    size_t args[4];
    size_t count = 0;

    for (size_t i = node->first_child; i != MATH_NO_NODE; i = program->nodes[i].next_sibling)
    {
        if (count < 4)
            args[count] = i;
        ++count;
    }

    if (count != expected || program->nodes[args[1]].type != MATH_NODE_NAME)
    {
        return math_fail(eval->error, MATH_STATUS_INVALID,
            expected == 4 ? "usage: %s(expr, var, from, to)" : "usage: %s(expr, var, value)",
            name);
    }

    double from = 0.0;
    double to = 0.0;
    math_status_t status = math_eval_node(eval, program, args[2], scope, &from);

    if (status == MATH_STATUS_OK && expected == 4)
        status = math_eval_node(eval, program, args[3], scope, &to);

    if (status != MATH_STATUS_OK)
        return status;

    math_binder_context_t binder;
    binder.eval = eval;
    binder.program = program;
    binder.body = args[0];
    binder.variable.name = math_program_name(program, &program->nodes[args[1]]);
    binder.variable.value = 0.0;
    binder.variable.parent = scope;

    if (is_sum || is_prod)
    {
        if (floor(from) != from || floor(to) != to || fabs(from) > 1e15 || fabs(to) > 1e15)
            return math_fail(eval->error, MATH_STATUS_INVALID,
                "%s: bounds must be integers", name);

        double total = is_prod ? 1.0 : 0.0;   /* empty ranges give 1 and 0 */

        for (long long i = (long long)from; i <= (long long)to; ++i)
        {
            double term = 0.0;
            binder.variable.value = (double)i;

            status = math_eval_node(eval, program, args[0], &binder.variable, &term);
            if (status != MATH_STATUS_OK)
                return status;

            total = is_prod ? total * term : total + term;

            status = math_eval_check(eval, total, name);
            if (status != MATH_STATUS_OK)
                return status;
        }

        *out = total;
        return MATH_STATUS_OK;
    }

    math_calc_status_t calc;
    double value = 0.0;
    double left = 0.0;
    double right = 0.0;

    if (strcmp(name, "lim") == 0)
    {
        const bool previous = eval->allow_infinite;
        bool one_sided = false;

        eval->allow_infinite = true;
        calc = math_calc_limit(math_binder_sample, &binder, from,
            &value, &left, &right, &one_sided);
        eval->allow_infinite = previous;
        eval->one_sided = eval->one_sided || one_sided;
    }
    else if (strcmp(name, "deriv") == 0)
    {
        calc = math_calc_derivative(math_binder_sample, &binder, from, &value);
    }
    else if (is_int)
    {
        calc = math_calc_integral(math_binder_sample, &binder, from, to, &value);
    }
    else
    {
        calc = math_calc_root(math_binder_sample, &binder, from, &value);
    }

    if (calc == MATH_CALC_ABORTED)
        return math_fail(eval->error, MATH_STATUS_ERROR, "%s: evaluation aborted", name);

    if (calc == MATH_CALC_NO_LIMIT)
        return math_fail(eval->error, MATH_STATUS_INVALID,
            "limit does not exist (left: %.10g, right: %.10g)", left, right);

    if (calc != MATH_CALC_OK)
        return math_fail(eval->error, MATH_STATUS_INVALID,
            "%s: %s", name, math_calc_message(calc));

    *out = value;
    return MATH_STATUS_OK;
}

static inline math_status_t math_eval_call(
    math_eval_t* eval, const math_program_t* program, const math_node_t* node,
    const math_scope_t* scope, double* out)
{
    const char* name = math_program_name(program, node);

    if (math_is_binder(name))
        return math_eval_binder(eval, program, node, name, scope, out);

    math_symbol_t symbol;
    memset(&symbol, 0, sizeof(symbol));

    if (!eval->lookup.find ||
        eval->lookup.find(eval->lookup.context, name, &symbol) != MATH_STATUS_OK)
        return math_fail(eval->error, MATH_STATUS_INVALID, "unknown function '%s'", name);

    if (symbol.type != MATH_SYMBOL_FUNCTION && symbol.type != MATH_SYMBOL_EXPRESSION)
        return math_fail(eval->error, MATH_STATUS_INVALID, "'%s' is not a function", name);

    size_t count = 0;
    for (size_t i = node->first_child; i != MATH_NO_NODE; i = program->nodes[i].next_sibling)
        ++count;

    if (symbol.type == MATH_SYMBOL_EXPRESSION &&
        count != symbol.value.expression.parameter_count)
        return math_fail(eval->error, MATH_STATUS_INVALID, "%s expects %lu argument(s)",
            name, (unsigned long)symbol.value.expression.parameter_count);

    /* Values first, then (for user functions) one scope entry per value. */
    double small_values[4];
    math_scope_t small_scope[4];
    double* values = small_values;
    math_scope_t* frame = small_scope;

    if (count > 4)
    {
        values = (double*)malloc(count * sizeof(*values));
        frame = (math_scope_t*)malloc(count * sizeof(*frame));

        if (!values || !frame)
        {
            free(values);
            free(frame);
            return math_fail(eval->error, MATH_STATUS_ERROR, "out of memory");
        }
    }

    math_status_t status = MATH_STATUS_OK;
    size_t n = 0;

    for (size_t i = node->first_child;
         i != MATH_NO_NODE && status == MATH_STATUS_OK;
         i = program->nodes[i].next_sibling)
    {
        status = math_eval_node(eval, program, i, scope, &values[n++]);
    }

    if (status == MATH_STATUS_OK && symbol.type == MATH_SYMBOL_FUNCTION)
    {
        status = symbol.value.function.call(
            symbol.value.function.context, values, count, out, eval->error);

        if (status == MATH_STATUS_OK)
            status = math_eval_check(eval, *out, name);
    }
    else if (status == MATH_STATUS_OK)
    {
        if (eval->calls >= MATH_EVAL_MAX_CALLS)
        {
            status = math_fail(eval->error, MATH_STATUS_ERROR,
                "recursion too deep in '%s'", name);
        }
        else
        {
            /* A fresh chain: the body sees its parameters and globals only. */
            const math_user_function_t* user = &symbol.value.expression;

            for (size_t i = 0; i < count; ++i)
            {
                frame[i].name = user->parameters[i];
                frame[i].value = values[i];
                frame[i].parent = i ? &frame[i - 1] : NULL;
            }

            ++eval->calls;
            status = math_eval_node(eval, user->body, user->body->root,
                count ? &frame[count - 1] : NULL, out);
            --eval->calls;
        }
    }

    if (values != small_values)
    {
        free(values);
        free(frame);
    }

    return status;
}

static inline math_status_t math_eval_inner(
    math_eval_t* eval, const math_program_t* program, const math_node_t* node,
    const math_scope_t* scope, double* out)
{
    if (node->type == MATH_NODE_NUMBER)
    {
        *out = node->number;
        return MATH_STATUS_OK;
    }

    if (node->type == MATH_NODE_NAME)
    {
        const char* name = math_program_name(program, node);

        for (const math_scope_t* s = scope; s; s = s->parent)
        {
            if (strcmp(s->name, name) == 0)
            {
                *out = s->value;
                return MATH_STATUS_OK;
            }
        }

        math_symbol_t symbol;
        memset(&symbol, 0, sizeof(symbol));

        if (!eval->lookup.find ||
            eval->lookup.find(eval->lookup.context, name, &symbol) != MATH_STATUS_OK)
            return math_fail(eval->error, MATH_STATUS_INVALID, "unknown name '%s'", name);

        if (symbol.type != MATH_SYMBOL_NUMBER)
            return math_fail(eval->error, MATH_STATUS_INVALID,
                "'%s' is a function; call it with (...)", name);

        *out = symbol.value.number;
        return MATH_STATUS_OK;
    }

    if (node->type == MATH_NODE_CALL)
        return math_eval_call(eval, program, node, scope, out);

    double left = 0.0;
    double right = 0.0;

    math_status_t status = math_eval_node(eval, program, node->first_child, scope, &left);
    if (status != MATH_STATUS_OK)
        return status;

    if (node->type == MATH_NODE_NEGATE)
    {
        *out = -left;
        return MATH_STATUS_OK;
    }

    if (node->type == MATH_NODE_FACTORIAL)
    {
        if (isinf(left) && left > 0.0 && eval->allow_infinite)
        {
            *out = left;
            return MATH_STATUS_OK;
        }

        if (math_factorial(left, out) != MATH_STATUS_OK)
        {
            if (left > 170.0 && eval->allow_infinite)
            {
                *out = (double)INFINITY;
                return MATH_STATUS_OK;
            }
            return math_fail(eval->error, MATH_STATUS_INVALID,
                left > 170.0 ? "factorial overflow (%.10g!)"
                             : "factorial is undefined for %.10g", left);
        }
        return MATH_STATUS_OK;
    }

    status = math_eval_node(eval, program,
        program->nodes[node->first_child].next_sibling, scope, &right);
    if (status != MATH_STATUS_OK)
        return status;

    switch (node->type)
    {
        case MATH_NODE_ADD:      *out = left + right; break;
        case MATH_NODE_SUBTRACT: *out = left - right; break;
        case MATH_NODE_MULTIPLY: *out = left * right; break;
        case MATH_NODE_POWER:    *out = pow(left, right); break;

        case MATH_NODE_DIVIDE:
            if (right == 0.0)
                return math_fail(eval->error, MATH_STATUS_INVALID, "division by zero");
            *out = left / right;
            break;

        default:
            return math_fail(eval->error, MATH_STATUS_ERROR, "corrupt expression");
    }

    return math_eval_check(eval, *out, "arithmetic");
}

static inline math_status_t math_eval_node(
    math_eval_t* eval, const math_program_t* program, size_t index,
    const math_scope_t* scope, double* out)
{
    if (index >= program->node_count)
        return math_fail(eval->error, MATH_STATUS_ERROR, "empty expression");

    if (eval->budget == 0)
        return math_fail(eval->error, MATH_STATUS_ERROR,
            "evaluation took too long (range too large?)");

    if (eval->depth >= MATH_EVAL_MAX_DEPTH)
        return math_fail(eval->error, MATH_STATUS_ERROR, "expression is too deep");

    --eval->budget;
    ++eval->depth;

    const math_status_t status =
        math_eval_inner(eval, program, &program->nodes[index], scope, out);

    --eval->depth;
    return status;
}

static inline math_status_t math_evaluate(
    math_eval_t* eval, const math_program_t* program, double* out)
{
    if (!eval || !program || !out)
        return MATH_STATUS_ERROR;

    double value = 0.0;
    const math_status_t status =
        math_eval_node(eval, program, program->root, NULL, &value);

    if (status == MATH_STATUS_OK)
        *out = value;

    return status;
}

#if defined(__cplusplus)
}
#endif

#endif /* MATHPARSER_H */
