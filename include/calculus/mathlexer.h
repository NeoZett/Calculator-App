// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef MATHLEXER_H
#define MATHLEXER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifndef MATH_LEXER_TOKEN_CAPACITY
#define MATH_LEXER_TOKEN_CAPACITY 256
#endif

#if MATH_LEXER_TOKEN_CAPACITY < 2
#error "MATH_LEXER_TOKEN_CAPACITY must be at least 2"
#endif

/* Characters of lookahead. "2e+x" needs three to see that 'e' is not an exponent. */
#define MATH_LEXER_LOOKAHEAD 3

#if defined(__cplusplus)
extern "C" {
#endif

typedef enum
{
    MATH_STATUS_OK = 0,
    MATH_STATUS_EOF,
    MATH_STATUS_INVALID,    /* bad input or a math domain error */
    MATH_STATUS_ERROR       /* internal, I/O, memory or resource limit */
} math_status_t;

typedef math_status_t (*math_reader_fn)(void* context, int* value);

typedef struct
{
    math_reader_fn read;
    void* context;
} math_reader_t;

typedef struct
{
    const char* data;
    size_t length;
    size_t offset;
} math_string_reader_t;

static inline math_status_t math_string_read(void* context, int* value)
{
    math_string_reader_t* source = (math_string_reader_t*)context;

    if (!source || !value || source->offset > source->length)
        return MATH_STATUS_ERROR;

    if (source->offset == source->length)
        return MATH_STATUS_EOF;

    if (!source->data)
        return MATH_STATUS_ERROR;

    *value = (unsigned char)source->data[source->offset++];
    return MATH_STATUS_OK;
}

typedef struct
{
    FILE* fptr;
} math_file_reader_t;

static inline void math_file_reader_init(math_file_reader_t* reader)
{
    if (reader)
        reader->fptr = NULL;
}

static inline math_status_t math_file_reader_open(
    math_file_reader_t* reader,
    const char* path)
{
    if (!reader || !path || !path[0] || reader->fptr)
        return MATH_STATUS_ERROR;

#if defined(_MSC_VER)
    if (fopen_s(&reader->fptr, path, "rb") != 0)
        reader->fptr = NULL;
#else
    reader->fptr = fopen(path, "rb");
#endif

    return reader->fptr ? MATH_STATUS_OK : MATH_STATUS_ERROR;
}

static inline math_status_t math_file_reader_close(math_file_reader_t* reader)
{
    if (!reader)
        return MATH_STATUS_ERROR;

    if (!reader->fptr)
        return MATH_STATUS_OK;

    FILE* fptr = reader->fptr;
    reader->fptr = NULL;

    return fclose(fptr) == 0 ? MATH_STATUS_OK : MATH_STATUS_ERROR;
}

static inline bool math_file_reader_is_open(const math_file_reader_t* reader)
{
    return reader && reader->fptr != NULL;
}

static inline math_status_t math_file_read(void* context, int* value)
{
    math_file_reader_t* reader = (math_file_reader_t*)context;

    if (!reader || !value || !reader->fptr)
        return MATH_STATUS_ERROR;

    const int next = fgetc(reader->fptr);

    if (next != EOF)
    {
        *value = next;
        return MATH_STATUS_OK;
    }

    return ferror(reader->fptr) ? MATH_STATUS_ERROR : MATH_STATUS_EOF;
}

typedef struct
{
    size_t offset;
    size_t line;
    size_t column;
} math_position_t;

typedef enum
{
    MATH_TOKEN_NONE = 0,
    MATH_TOKEN_NUMBER,
    MATH_TOKEN_IDENTIFIER,
    MATH_TOKEN_PLUS,
    MATH_TOKEN_MINUS,
    MATH_TOKEN_MULTIPLY,
    MATH_TOKEN_DIVIDE,
    MATH_TOKEN_POWER,
    MATH_TOKEN_FACTORIAL,
    MATH_TOKEN_LPAREN,
    MATH_TOKEN_RPAREN,
    MATH_TOKEN_COMMA,
    MATH_TOKEN_WHITESPACE,
    MATH_TOKEN_EOF,
    MATH_TOKEN_INVALID
} math_token_type_t;

typedef struct
{
    math_token_type_t type;
    math_position_t start;
    math_position_t end;
    const char* lexeme;     /* valid until the next call on the same lexer */
    size_t length;
} math_token_t;

typedef math_status_t (*math_processor_fn)(void* context, const math_token_t* token);

typedef struct
{
    math_reader_t reader;
    math_processor_fn processor;
    void* processor_context;
    math_position_t position;               /* of the next unconsumed character */
    int lookahead[MATH_LEXER_LOOKAHEAD];
    size_t lookahead_count;
    math_status_t status;
    bool initialized;
    bool finished;
    bool reader_eof;
    char buffer[MATH_LEXER_TOKEN_CAPACITY];
} math_lexer_t;

static inline bool math_lexer_is_digit(int value)
{
    return value >= '0' && value <= '9';
}

static inline bool math_lexer_is_alpha(int value)
{
    return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z');
}

static inline bool math_lexer_is_alnum(int value)
{
    return math_lexer_is_alpha(value) || math_lexer_is_digit(value);
}

static inline bool math_lexer_is_space(int value)
{
    return value == ' ' || value == '\t' || value == '\n' ||
           value == '\r' || value == '\f' || value == '\v';
}

/* Returns the character `ahead` places past the cursor, or EOF. */
static inline int math_lexer_peek_at(math_lexer_t* lexer, size_t ahead)
{
    if (!lexer || !lexer->initialized || ahead >= MATH_LEXER_LOOKAHEAD)
        return EOF;

    while (lexer->lookahead_count <= ahead)
    {
        if (lexer->status != MATH_STATUS_OK || lexer->reader_eof)
            return EOF;

        int value = 0;
        const math_status_t status = lexer->reader.read(lexer->reader.context, &value);

        if (status == MATH_STATUS_EOF)
        {
            lexer->reader_eof = true;
            return EOF;
        }

        if (status != MATH_STATUS_OK || value < 0 || value > 255)
        {
            lexer->status = status == MATH_STATUS_OK ? MATH_STATUS_ERROR : status;
            return EOF;
        }

        lexer->lookahead[lexer->lookahead_count++] = value;
    }

    return lexer->lookahead[ahead];
}

static inline int math_lexer_peek(math_lexer_t* lexer)
{
    return math_lexer_peek_at(lexer, 0);
}

static inline int math_lexer_take(math_lexer_t* lexer)
{
    const int value = math_lexer_peek(lexer);

    if (value == EOF)
        return EOF;

    --lexer->lookahead_count;
    memmove(lexer->lookahead, lexer->lookahead + 1,
            lexer->lookahead_count * sizeof(lexer->lookahead[0]));

    ++lexer->position.offset;

    if (value == '\n')
    {
        ++lexer->position.line;
        lexer->position.column = 1;
    }
    else
    {
        ++lexer->position.column;
    }

    return value;
}

/* Consumes one character into the token buffer. False if the token is too long. */
static inline bool math_lexer_consume(math_lexer_t* lexer, size_t* length)
{
    if (*length >= MATH_LEXER_TOKEN_CAPACITY - 1)
        return false;

    lexer->buffer[(*length)++] = (char)math_lexer_take(lexer);
    return true;
}

static inline bool math_lexer_consume_digits(
    math_lexer_t* lexer,
    size_t* length,
    bool* any)
{
    while (math_lexer_is_digit(math_lexer_peek(lexer)))
    {
        *any = true;
        if (!math_lexer_consume(lexer, length))
            return false;
    }

    return true;
}

static inline void math_lexer_init(
    math_lexer_t* lexer,
    math_reader_t reader,
    math_processor_fn processor,
    void* processor_context)
{
    if (!lexer)
        return;

    memset(lexer, 0, sizeof(*lexer));
    lexer->reader = reader;
    lexer->processor = processor;
    lexer->processor_context = processor_context;
    lexer->position.line = 1;
    lexer->position.column = 1;
    lexer->initialized = reader.read != NULL;
    lexer->status = lexer->initialized ? MATH_STATUS_OK : MATH_STATUS_ERROR;

    /* Skip a UTF-8 byte order mark, which Windows editors like to add. */
    if (math_lexer_peek_at(lexer, 0) == 0xEF &&
        math_lexer_peek_at(lexer, 1) == 0xBB &&
        math_lexer_peek_at(lexer, 2) == 0xBF)
    {
        lexer->lookahead_count = 0;
        lexer->position.offset = 3;
    }
}

static inline math_status_t math_lexer_next(math_lexer_t* lexer, math_token_t* token)
{
    if (!lexer || !token || !lexer->initialized)
        return MATH_STATUS_ERROR;

    if (lexer->status != MATH_STATUS_OK)
        return lexer->status;

    token->start = lexer->position;
    token->end = lexer->position;
    token->lexeme = NULL;
    token->length = 0;

    const int current = math_lexer_peek(lexer);

    if (lexer->status != MATH_STATUS_OK)
        return lexer->status;

    if (lexer->finished || current == EOF)
    {
        token->type = MATH_TOKEN_EOF;
        lexer->finished = true;
        return MATH_STATUS_EOF;
    }

    size_t length = 0;
    math_token_type_t type = MATH_TOKEN_INVALID;
    bool fits = true;

    if (math_lexer_is_space(current))
    {
        type = MATH_TOKEN_WHITESPACE;

        while (fits && math_lexer_is_space(math_lexer_peek(lexer)))
        {
            /* Whitespace runs are unbounded; keep only what fits. */
            if (length < MATH_LEXER_TOKEN_CAPACITY - 1)
                fits = math_lexer_consume(lexer, &length);
            else
                math_lexer_take(lexer);
        }
    }
    else if (math_lexer_is_digit(current) || current == '.')
    {
        bool has_digits = false;

        fits = math_lexer_consume_digits(lexer, &length, &has_digits);

        if (fits && math_lexer_peek(lexer) == '.')
        {
            fits = math_lexer_consume(lexer, &length) &&
                   math_lexer_consume_digits(lexer, &length, &has_digits);
        }

        /* 'e' starts an exponent only when digits follow, so "2e" means 2*e. */
        const int marker = math_lexer_peek(lexer);
        if (fits && has_digits && (marker == 'e' || marker == 'E'))
        {
            const int sign = math_lexer_peek_at(lexer, 1);
            const bool signed_exponent = sign == '+' || sign == '-';

            if (math_lexer_is_digit(signed_exponent ? math_lexer_peek_at(lexer, 2) : sign))
            {
                fits = math_lexer_consume(lexer, &length) &&
                       (!signed_exponent || math_lexer_consume(lexer, &length)) &&
                       math_lexer_consume_digits(lexer, &length, &has_digits);
            }
        }

        type = has_digits && math_lexer_peek(lexer) != '.'
            ? MATH_TOKEN_NUMBER
            : MATH_TOKEN_INVALID;
    }
    else if (math_lexer_is_alpha(current) || current == '_')
    {
        type = MATH_TOKEN_IDENTIFIER;

        while (fits &&
               (math_lexer_is_alnum(math_lexer_peek(lexer)) || math_lexer_peek(lexer) == '_'))
        {
            fits = math_lexer_consume(lexer, &length);
        }
    }
    else
    {
        switch (current)
        {
            case '+': type = MATH_TOKEN_PLUS; break;
            case '-': type = MATH_TOKEN_MINUS; break;
            case '*': type = MATH_TOKEN_MULTIPLY; break;
            case '/': type = MATH_TOKEN_DIVIDE; break;
            case '^': type = MATH_TOKEN_POWER; break;
            case '!': type = MATH_TOKEN_FACTORIAL; break;
            case '(': type = MATH_TOKEN_LPAREN; break;
            case ')': type = MATH_TOKEN_RPAREN; break;
            case ',': type = MATH_TOKEN_COMMA; break;
            default:  type = MATH_TOKEN_INVALID; break;
        }

        fits = math_lexer_consume(lexer, &length);
    }

    if (lexer->status != MATH_STATUS_OK)
        return lexer->status;

    lexer->buffer[length] = '\0';
    token->type = fits ? type : MATH_TOKEN_INVALID;
    token->end = lexer->position;
    token->lexeme = lexer->buffer;
    token->length = length;

    if (!fits)
    {
        lexer->status = MATH_STATUS_ERROR;
        return MATH_STATUS_ERROR;
    }

    return type == MATH_TOKEN_INVALID ? MATH_STATUS_INVALID : MATH_STATUS_OK;
}

static inline math_status_t math_lexer_run(math_lexer_t* lexer)
{
    if (!lexer || !lexer->initialized || !lexer->processor)
        return MATH_STATUS_ERROR;

    math_token_t token;

    for (;;)
    {
        const math_status_t status = math_lexer_next(lexer, &token);

        if (status == MATH_STATUS_EOF)
            return MATH_STATUS_OK;

        if (status != MATH_STATUS_OK)
            return status;

        const math_status_t result = lexer->processor(lexer->processor_context, &token);

        if (result != MATH_STATUS_OK)
        {
            lexer->status = result == MATH_STATUS_EOF ? MATH_STATUS_ERROR : result;
            return lexer->status;
        }
    }
}

#if defined(__cplusplus)
}
#endif

#endif /* MATHLEXER_H */
