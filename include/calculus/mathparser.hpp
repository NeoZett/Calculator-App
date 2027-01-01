// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef MATHPARSER_HPP
#define MATHPARSER_HPP

#include <calculus/mathparser.h>
#include <calculus/mathlexer.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace MathParser
{
    class Error : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };

    // Owns a parsed expression tree.
    class Program
    {
    private:
        math_program_t handle_;

    public:
        Program() noexcept { math_program_init(&handle_); }

        explicit Program(math_reader_t reader) : Program()
        {
            // The delegated constructor has finished, so ~Program runs on throw.
            math_error_t error{};
            if (math_parse(reader, &handle_, &error) != MATH_STATUS_OK)
                throw Error(error.message);
        }

        explicit Program(const std::string& text) : Program()
        {
            MathLexer::Reader::StringReader reader(text);
            math_error_t error{};
            if (math_parse(reader.get_reader(), &handle_, &error) != MATH_STATUS_OK)
                throw Error(error.message);
        }

        ~Program() { math_program_free(&handle_); }

        Program(const Program&) = delete;
        Program& operator=(const Program&) = delete;

        Program(Program&& other) noexcept : handle_(other.handle_)
        {
            math_program_init(&other.handle_);
        }

        Program& operator=(Program&& other) noexcept
        {
            if (this != &other)
            {
                math_program_free(&handle_);
                handle_ = other.handle_;
                math_program_init(&other.handle_);
            }
            return *this;
        }

        const math_program_t& native_handle() const noexcept { return handle_; }
    };

    class LookupTable
    {
    public:
        // Report failures by throwing; the message reaches the user.
        using Function = std::function<double(
            const double* arguments,
            std::size_t argument_count)>;

    private:
        struct UserFunction
        {
            Program body;
            std::vector<std::string> parameters;
            std::vector<const char*> parameter_names;
        };

        // shared_ptr keeps the pointers handed to C stable, even across copies.
        using Entry = std::variant<
            double,
            std::shared_ptr<const Function>,
            std::shared_ptr<const UserFunction>>;

        std::unordered_map<std::string, Entry> symbols;
        std::unordered_set<std::string> locked;

        void require_writable(const std::string& identifier) const
        {
            if (locked.count(identifier) != 0 || math_is_binder(identifier.c_str()))
                throw Error("'" + identifier + "' is built in and cannot be redefined");
        }

        static math_status_t invoke(
            void* context,
            const double* arguments,
            std::size_t argument_count,
            double* result,
            math_error_t* error) noexcept
        {
            if (!context || !result)
                return math_fail(error, MATH_STATUS_ERROR, "invalid function call");

            try
            {
                *result = (*static_cast<const Function*>(context))(arguments, argument_count);
                return MATH_STATUS_OK;
            }
            catch (const std::exception& ex)
            {
                return math_fail(error, MATH_STATUS_INVALID, "%s", ex.what());
            }
            catch (...)
            {
                return math_fail(error, MATH_STATUS_ERROR, "function failed");
            }
        }

    public:
        void set(std::string identifier, double value)
        {
            require_writable(identifier);
            symbols.insert_or_assign(std::move(identifier), Entry{ value });
        }

        void set_function(std::string identifier, Function function)
        {
            require_writable(identifier);
            if (!function)
                throw Error("empty function");

            symbols.insert_or_assign(std::move(identifier),
                Entry{ std::make_shared<const Function>(std::move(function)) });
        }

        // Defines name(parameters...) = body. Syntax is checked now; names are
        // resolved when called.
        void define(
            std::string identifier,
            std::vector<std::string> parameters,
            const std::string& body)
        {
            require_writable(identifier);

            std::unordered_set<std::string> seen;
            for (const std::string& parameter : parameters)
            {
                if (!seen.insert(parameter).second)
                    throw Error("duplicate parameter '" + parameter + "'");
            }

            auto function = std::make_shared<UserFunction>();
            function->body = Program(body);
            function->parameters = std::move(parameters);
            for (const std::string& parameter : function->parameters)
                function->parameter_names.push_back(parameter.c_str());

            symbols.insert_or_assign(std::move(identifier),
                Entry{ std::shared_ptr<const UserFunction>(std::move(function)) });
        }

        // Makes every symbol defined so far read-only.
        void lock()
        {
            for (const auto& [name, entry] : symbols)
                locked.insert(name);
        }

        bool is_locked(const std::string& identifier) const
        {
            return locked.count(identifier) != 0;
        }

        bool erase(const std::string& identifier)
        {
            return locked.count(identifier) == 0 && symbols.erase(identifier) != 0;
        }

        void clear() noexcept
        {
            symbols.clear();
            locked.clear();
        }

        bool contains(const std::string& identifier) const
        {
            return symbols.find(identifier) != symbols.end();
        }

        bool empty() const noexcept { return symbols.empty(); }
        std::size_t size() const noexcept { return symbols.size(); }

        // A copy holding constants and functions, but no user variables.
        LookupTable without_variables() const
        {
            LookupTable copy = *this;
            for (auto it = copy.symbols.begin(); it != copy.symbols.end();)
            {
                if (std::holds_alternative<double>(it->second) && !copy.is_locked(it->first))
                    it = copy.symbols.erase(it);
                else
                    ++it;
            }
            return copy;
        }

        math_lookup_t native_lookup() noexcept
        {
            return { &LookupTable::lookup, this };
        }

        static math_status_t lookup(
            void* context,
            const char* identifier,
            math_symbol_t* result) noexcept
        {
            if (!context || !identifier || !result)
                return MATH_STATUS_ERROR;

            try
            {
                const auto& table = *static_cast<const LookupTable*>(context);
                const auto it = table.symbols.find(identifier);

                if (it == table.symbols.end())
                    return MATH_STATUS_INVALID;

                if (const auto* number = std::get_if<double>(&it->second))
                {
                    result->type = MATH_SYMBOL_NUMBER;
                    result->value.number = *number;
                }
                else if (const auto* native =
                    std::get_if<std::shared_ptr<const Function>>(&it->second))
                {
                    result->type = MATH_SYMBOL_FUNCTION;
                    result->value.function.call = &LookupTable::invoke;
                    result->value.function.context = const_cast<Function*>(native->get());
                }
                else
                {
                    const auto& user =
                        *std::get<std::shared_ptr<const UserFunction>>(it->second);

                    result->type = MATH_SYMBOL_EXPRESSION;
                    result->value.expression.body = &user.body.native_handle();
                    result->value.expression.parameters = user.parameter_names.data();
                    result->value.expression.parameter_count = user.parameter_names.size();
                }

                return MATH_STATUS_OK;
            }
            catch (...)
            {
                return MATH_STATUS_ERROR;
            }
        }
    };

    // Evaluates a parsed program; throws Error. `one_sided` reports whether a
    // lim() could only approach from one side.
    inline double evaluate(
        const Program& program,
        LookupTable& table,
        bool* one_sided = nullptr)
    {
        math_error_t error{};
        math_eval_t eval;
        math_eval_init(&eval, table.native_lookup(), &error);

        double value = 0.0;
        if (math_evaluate(&eval, &program.native_handle(), &value) != MATH_STATUS_OK)
            throw Error(error.message[0] ? error.message : "evaluation failed");

        if (one_sided)
            *one_sided = eval.one_sided;

        return value;
    }

    inline double evaluate(const std::string& text, LookupTable& table)
    {
        return evaluate(Program(text), table);
    }

    // Non-throwing interface: construct, run(), then try_result() or error().
    class Parser
    {
    private:
        math_reader_t reader_;
        LookupTable* table_;
        math_status_t status_ = MATH_STATUS_OK;
        double result_ = 0.0;
        bool resolved_ = false;
        math_error_t error_{};

    public:
        Parser(math_reader_t reader, LookupTable& table) noexcept
            : reader_(reader), table_(&table)
        {
        }

        Parser(const Parser&) = delete;
        Parser& operator=(const Parser&) = delete;

        math_status_t run() noexcept
        {
            if (resolved_ || status_ != MATH_STATUS_OK)
                return status_;

            math_program_t program;
            math_program_init(&program);
            status_ = math_parse(reader_, &program, &error_);

            if (status_ == MATH_STATUS_OK)
            {
                math_eval_t eval;
                math_eval_init(&eval, table_->native_lookup(), &error_);
                status_ = math_evaluate(&eval, &program, &result_);
                resolved_ = status_ == MATH_STATUS_OK;
            }

            math_program_free(&program);
            return status_;
        }

        bool try_result(double& value) const noexcept
        {
            if (resolved_)
                value = result_;
            return resolved_;
        }

        double result() const noexcept { return result_; }
        bool resolved() const noexcept { return resolved_; }
        math_status_t status() const noexcept { return status_; }
        const char* error() const noexcept { return error_.message; }
    };
}

#endif
