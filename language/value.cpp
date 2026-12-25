#include "value.hpp"

#include <algorithm>
#include <optional>
#include <stdexcept>

#include "../functions/function_tools.hpp"
#include "../number/cancel.hpp"
#include "../number/number_text.hpp"

// "Library-private" functions
namespace {
    using lang::Value;

    std::string Items_text(std::size_t count) {
        return std::to_string(count) + (count == 1 ? " item" : " items");
    }

    // The real function for numbers that would have a complex result, with "Complex results" off: its error gets
    // the hint to the setting. The kind of error stays, so it still marks the same place.
    Value Real_with_hint(const lang::Number_function& real, const std::vector<num::Number>& numbers) {
        const std::string hint(lang::COMPLEX_RESULTS_HINT);
        try {
            return real(numbers);
        } catch (const num::Cancelled_error&) {
            throw;
        } catch (const fn::Argument_error& e) {
            throw fn::Argument_error(e.Get_index(), e.what() + hint);
        } catch (const std::runtime_error& e) {
            throw std::runtime_error(e.what() + hint);
        }
    }

    // The result for real numbers, or nothing when they go to the complex function (Sqrt(-4) with "Complex results" on)
    std::optional<Value> Real_result(const lang::Scalar_functions& functions, const std::vector<num::Number>& numbers) {
        if (!functions.needs_complex || !functions.complex || !functions.needs_complex(numbers)) {
            return functions.real(numbers);
        }
        if (!functions.complex_results) {
            return Real_with_hint(functions.real, numbers);
        }
        return std::nullopt;
    }

    Value Element_wise_of(const std::vector<const Value*>& values, const lang::Scalar_functions& functions,
                          const std::atomic<bool>* cancel) {
        // The length of the lists at this level, from the first list
        std::optional<std::size_t> length;
        for (std::size_t i = 0; i < values.size(); i++) {
            if (!values[i]->Is_list()) {
                continue;
            }
            const std::size_t count = values[i]->Get_items().size();
            if (!length) {
                length = count;
            } else if (count != *length) {
                throw fn::Argument_error(i, "The lists do not have the same length: " + Items_text(*length) + " and "
                                            + Items_text(count));
            }
        }
        if (!length) {
            num::Check_cancel(cancel);
            const auto complex = std::ranges::find_if(values, [](const Value* value) { return value->Is_complex(); });
            if (complex == values.end()) {
                std::vector<num::Number> numbers;
                numbers.reserve(values.size());
                for (const Value* value : values) {
                    numbers.push_back(value->Get_number());
                }
                if (std::optional<Value> result = Real_result(functions, numbers)) {
                    return *std::move(result);
                }
            } else if (!functions.complex) {
                throw fn::Argument_error(static_cast<std::size_t>(complex - values.begin()), functions.complex_error);
            }
            std::vector<num::Complex> numbers;
            numbers.reserve(values.size());
            for (const Value* value : values) {
                numbers.push_back(value->Get_complex());
            }
            return Value(functions.complex(numbers));
        }
        std::vector<Value> items;
        items.reserve(*length);
        std::vector<const Value*> part(values.size());
        for (std::size_t item = 0; item < *length; item++) {
            for (std::size_t i = 0; i < values.size(); i++) {
                part[i] = values[i]->Is_list() ? &values[i]->Get_items()[item] : values[i];
            }
            items.push_back(Element_wise_of(part, functions, cancel));
        }
        return Value::Make_list(std::move(items));
    }

    // "budget": how many more numbers may be shown
    void Append_text(std::string& text, const Value& value, const dNumber::Output_settings& output,
                     const dNumber::Precision& precision, std::size_t& budget) {
        if (!value.Is_list()) {
            text += value.Is_complex() ? num::To_text(value.Get_complex(), output, precision)
                                       : num::To_text(value.Get_number(), output, precision);
            budget -= std::min<std::size_t>(budget, 1);
            return;
        }
        const std::vector<Value>& items = value.Get_items();
        text += "[";
        for (std::size_t i = 0; i < items.size(); i++) {
            if (i > 0) {
                text += ", ";
            }
            if (budget == 0) {
                text += num::ELLIPSIS + " (" + Items_text(items.size()) + ")";
                break;
            }
            Append_text(text, items[i], output, precision, budget);
        }
        text += "]";
    }
}

namespace lang {

    Value::Value() : data(num::Number::From_int(0)) {}

    Value::Value(num::Number number) : data(std::move(number)) {}

    Value::Value(const num::Complex& complex) : data(complex.Get_real()) {
        const num::Number& imaginary = complex.Get_imaginary();
        if (!imaginary.Is_zero()) {
            this->data = complex;
        } else if (!imaginary.Is_exact()) {
            this->data = complex.Get_real().Not_exact();
        }
    }

    Value Value::Make_list(std::vector<Value> items) {
        if (items.size() > MAX_LIST_LENGTH) {
            throw std::runtime_error("A list can have at most " + std::to_string(MAX_LIST_LENGTH) + " items");
        }
        auto list = std::make_shared<List>();
        for (const Value& item : items) {
            list->exact = list->exact && item.Is_exact();
            list->depth = std::max(list->depth, item.Get_depth() + 1);
        }
        if (list->depth > MAX_LIST_DEPTH) {
            throw std::runtime_error("Lists can be at most " + std::to_string(MAX_LIST_DEPTH) + " levels inside each other");
        }
        list->items = std::move(items);
        Value value;
        value.data = std::shared_ptr<const List>(std::move(list));
        return value;
    }

    const num::Number& Value::Get_number() const {
        if (this->Is_list()) {
            throw std::runtime_error("Expected a number here, not a list");
        }
        if (this->Is_complex()) {
            throw std::runtime_error("Expected a real number here, not a complex number");
        }
        return std::get<num::Number>(this->data);
    }

    num::Complex Value::Get_complex() const {
        if (this->Is_complex()) {
            return std::get<num::Complex>(this->data);
        }
        return num::Complex(this->Get_number());
    }

    const std::vector<Value>& Value::Get_items() const {
        if (!this->Is_list()) {
            throw std::runtime_error("Expected a list here, not a number");
        }
        return std::get<std::shared_ptr<const List>>(this->data)->items;
    }

    bool Value::Is_exact() const {
        if (this->Is_list()) {
            return std::get<std::shared_ptr<const List>>(this->data)->exact;
        }
        return this->Is_complex() ? std::get<num::Complex>(this->data).Is_exact_value() : std::get<num::Number>(this->data).Is_exact_value();
    }

    std::size_t Value::Get_depth() const {
        return this->Is_list() ? std::get<std::shared_ptr<const List>>(this->data)->depth : 0;
    }

    Value Element_wise(std::span<const Value> values, const Scalar_functions& functions, const std::atomic<bool>* cancel) {
        std::vector<const Value*> pointers;
        pointers.reserve(values.size());
        for (const Value& value : values) {
            pointers.push_back(&value);
        }
        return Element_wise_of(pointers, functions, cancel);
    }

    Value Element_wise(std::span<const Value> values, const Number_function& function, const std::atomic<bool>* cancel) {
        return Element_wise(values, Scalar_functions{function}, cancel);
    }

    Value Element_wise(const Value& value, const std::function<num::Number(const num::Number&)>& real,
                       const std::function<num::Complex(const num::Complex&)>& complex) {
        Scalar_functions functions{[&](const std::vector<num::Number>& numbers) { return real(numbers[0]); },
                                   [&](const std::vector<num::Complex>& numbers) { return complex(numbers[0]); }};
        return Element_wise(std::span<const Value>(&value, 1), functions);
    }

    Value Element_wise(const Value& value, const std::function<num::Number(const num::Number&)>& function) {
        return Element_wise(std::span<const Value>(&value, 1), [&](const std::vector<num::Number>& numbers) {
            return function(numbers[0]);
        });
    }

    std::optional<std::string> Value_to_input_text(const Value& value, const dNumber::Precision& precision, std::size_t max_bytes) {
        if (!value.Is_list()) {
            std::string text = value.Is_complex() ? num::To_input_text(value.Get_complex(), precision)
                                                  : num::To_input_text(value.Get_number(), precision);
            return text.size() <= max_bytes ? std::optional<std::string>(std::move(text)) : std::nullopt;
        }
        std::string text = "[";
        for (const Value& item : value.Get_items()) {
            if (text.size() > 1) {
                text += ", ";
            }
            const std::optional<std::string> item_text = Value_to_input_text(item, precision, max_bytes - std::min(max_bytes, text.size()));
            if (!item_text) {
                return std::nullopt;
            }
            text += *item_text;
        }
        text += "]";
        return text.size() <= max_bytes ? std::optional<std::string>(std::move(text)) : std::nullopt;
    }

    std::string Value_to_text(const Value& value, const dNumber::Output_settings& output, const dNumber::Precision& precision) {
        std::string text;
        std::size_t budget = MAX_SHOWN_ITEMS;
        Append_text(text, value, output, precision, budget);
        return text;
    }
}
