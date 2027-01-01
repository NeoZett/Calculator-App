// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef MATHLEXER_HPP
#define MATHLEXER_HPP

#include <calculus/mathlexer.h>

#include <cstddef>
#include <string>

namespace MathLexer
{
    namespace Reader
    {
        class StringReader
        {
        private:
            math_string_reader_t handle{};

        public:
            // The string is viewed, not copied: it must outlive the reader.
            explicit StringReader(const std::string& text) noexcept
                : handle{ text.data(), text.size(), 0 }
            {
            }

            StringReader(const std::string&&) = delete;
            StringReader(const StringReader&) = delete;
            StringReader& operator=(const StringReader&) = delete;

            math_reader_t get_reader() noexcept
            {
                return { &math_string_read, &handle };
            }

            std::size_t position() const noexcept { return handle.offset; }
            bool finished() const noexcept { return handle.offset >= handle.length; }
            const math_string_reader_t& get_handle() const noexcept { return handle; }
        };

        class FileReader
        {
        private:
            math_file_reader_t handle{};

        public:
            FileReader() noexcept { math_file_reader_init(&handle); }
            ~FileReader() { math_file_reader_close(&handle); }

            FileReader(const FileReader&) = delete;
            FileReader& operator=(const FileReader&) = delete;

            math_reader_t get_reader() noexcept
            {
                return { &math_file_read, &handle };
            }

            math_status_t open(const char* path) noexcept
            {
                return math_file_reader_open(&handle, path);
            }

            math_status_t open(const std::string& path) noexcept
            {
                return open(path.c_str());
            }

            math_status_t close() noexcept { return math_file_reader_close(&handle); }
            bool is_open() const noexcept { return math_file_reader_is_open(&handle); }
            const math_file_reader_t& get_handle() const noexcept { return handle; }
        };
    }

    class Lexer
    {
    private:
        math_lexer_t handle{};

    public:
        explicit Lexer(
            math_reader_t reader,
            math_processor_fn processor = nullptr,
            void* processor_context = nullptr) noexcept
        {
            math_lexer_init(&handle, reader, processor, processor_context);
        }

        // Tokens point into the lexer's buffer, so it must not move.
        Lexer(const Lexer&) = delete;
        Lexer& operator=(const Lexer&) = delete;

        math_status_t next(math_token_t* token) noexcept
        {
            return math_lexer_next(&handle, token);
        }

        math_status_t next(math_token_t& token) noexcept { return next(&token); }
        math_status_t run() noexcept { return math_lexer_run(&handle); }

        bool initialized() const noexcept { return handle.initialized; }
        bool finished() const noexcept { return handle.finished; }
        math_status_t status() const noexcept { return handle.status; }
        const math_lexer_t& get_handle() const noexcept { return handle; }
    };
}

#endif
