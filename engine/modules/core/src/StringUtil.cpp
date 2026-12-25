#include "nexus/core/StringUtil.h"
#include "nexus/debug/LogDispatcher.h"

#include <locale>     // For std::tolower, std::toupper with locale
#include <cctype>
#include <algorithm>  // For std::transform, std::find_if, std::find_if_not
#include <string>
#include "nexus/container/Array.h"
#include <map>
#include <string_view>
#include <format>

// C++20 ranges
#include <iostream>
#include <ranges>

USING_NAMESPACE_NXS;

DEFINE_LOG(StrUtil);

// Helper function for character conversion (locale-independent if possible)
char StrUtil::ToLowerChar(const char c)
{
    // Use static locale to avoid recreation overhead if performance is critical,
    // otherwise std::tolower works fine. For ASCII/common usage, ::tolower is simpler.
    return CAST<char>(std::tolower(CAST<unsigned char>(c)));
}

char StrUtil::ToUpperChar(const char c)
{
    return CAST<char>(std::toupper(CAST<unsigned char>(c)));
}

bool StrUtil::IsWhitespace(const char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

std::string StrUtil::TrimLeft(const std::string_view original, const std::string_view delimiters)
{
    // C++17 string_view::find_first_not_of
    const size_t firstChar = original.find_first_not_of(delimiters);
    if (std::string_view::npos == firstChar)
    {
        // All characters are delimiters, return empty string
        return "";
    }
    return std::string(original.substr(firstChar));
}

std::string StrUtil::TrimRight(const std::string_view original, const std::string_view delimiters)
{
    // C++17 string_view::find_last_not_of
    const size_t lastChar = original.find_last_not_of(delimiters);
    if (std::string_view::npos == lastChar)
    {
        // All characters are delimiters, return empty string
        return "";
    }
    // Substr needs length, which is (lastChar_index - firstChar_index + 1)
    return std::string(original.substr(0, lastChar + 1));
}

std::string StrUtil::Trim(const std::string_view original, const std::string_view delimiters)
{
    // Chains the trim functions.
    // No need for try-catch for these std::string_view operations.
    return TrimLeft(TrimRight(original, delimiters), delimiters);
}

std::string& StrUtil::Replace(std::string& src, const std::string_view subStr, const std::string_view newSubStr)
{
    if (subStr.empty()) return src;
    if (const size_t index = src.find(subStr); index != std::string::npos)
    {
        src.replace(index, subStr.size(), newSubStr);
    }
    return src;
}

std::string StrUtil::Replace(const std::string_view src, const std::string_view subStr, const std::string_view newSubStr)
{
    // Create a copy, then call the modifying version
    std::string result(src);
    StrUtil::Replace(result, subStr, newSubStr); // Explicitly qualify StrUtil
    return result;
}

std::string& StrUtil::ReplaceAll(std::string& src, const std::string_view subStr, const std::string_view newSubStr)
{
    if (subStr.empty()) return src;
    // Use a loop with find and replace
    size_t pos = 0;
    while ((pos = src.find(subStr, pos)) != std::string::npos)
    {
        src.replace(pos, subStr.length(), newSubStr);
        pos += newSubStr.length(); // Advance past the newly inserted substring
    }
    return src;
}

std::string StrUtil::ReplaceAll(const std::string_view src, const std::string_view subStr, const std::string_view newSubStr)
{
    // Create a copy, then call the modifying version
    std::string result(src);
    StrUtil::ReplaceAll(result, subStr, newSubStr);
    return result;
}

std::string& StrUtil::ReplaceAll(std::string& src, const std::map<std::string, std::string>& replaceMapping)
{
    for (const auto& [fst, snd] : replaceMapping)
    {
        // Use the string_view overloads for efficiency if map keys/values are temporary or can be used as such
        StrUtil::ReplaceAll(src, fst, snd);
    }
    return src;
}

std::string StrUtil::ReplaceAll(const std::string_view src, const std::map<std::string, std::string>& replaceMapping)
{
    std::string result(src);
    StrUtil::ReplaceAll(result, replaceMapping);
    return result;
}

std::string& StrUtil::ToLower(std::string& str)
{
    // std::transform works well. Using the static helper for character conversion.
    std::ranges::transform(str, str.begin(), StrUtil::ToLowerChar);
    return str;
}

std::string StrUtil::ToLower(const std::string_view str)
{
    std::string copy(str); // Create a copy from string_view
    StrUtil::ToLower(copy); // Modify the copy
    return copy; // Return the modified copy (RVO/NRVO apply)
}

std::string& StrUtil::ToUpper(std::string& str)
{
    std::ranges::transform(str, str.begin(), StrUtil::ToUpperChar);
    return str;
}

std::string StrUtil::ToUpper(const std::string_view str)
{
    std::string copy(str);
    StrUtil::ToUpper(copy);
    return copy;
}

Array<std::string> StrUtil::Split(const std::string_view str, const std::string_view delimiters)
{
    Array<std::string> tokens;
    if (str.empty()) {
        return tokens;
    }
    if (delimiters.empty()) {
        return {str.data()};
    }

    size_t index = 0;
    size_t count = 0;
    for (size_t i = 0; i < str.size(); ++i)
    {
        if (delimiters.find(str[i]) == std::string::npos) {
            ++count;
            continue;
        }
        // count == 0 means we found the delimeter itself.
        if (count != 0) {
            tokens.emplace_back(std::string(str.substr(index, count)));
        }
        index = i+1;
        count = 0;
    }
    if (count != 0) {
        tokens.emplace_back(std::string(str.substr(index, count)));
    }

    return tokens;
}

Array<std::string> StrUtil::Split(std::string_view str, char delimiter)
{
    Array<std::string> tokens;
    if (str.empty())
    {
        return tokens;
    }

    for (const auto& segment : str | std::views::split(delimiter) | std::views::filter([](auto sv){ return !sv.empty(); }))
    {
        tokens.emplace_back(segment.begin(), segment.end());
    }
    return tokens;
}

std::string StrUtil::Join(const Array<std::string_view>& tokens, std::string_view delimiter)
{
    if (tokens.empty()) return {};

#if NXS_HAS_CPP23_STRING_JOIN_RANGES
    auto joined_view = tokens | std::views::join_with(delimiter);
    
    // Materialize into a single std::string (C++23)
    std::string result = joined_view | std::ranges::to<std::string>(); 
#else
    size_t total_size = delimiter.size() * (tokens.size() - 1);
    for (std::string_view part : tokens) {
        total_size += part.size();
    }

    std::string result;
    result.reserve(total_size); // Single heap allocation

    result.append(tokens[0]);
    for (size_t i = 1; i < tokens.size(); ++i) {
        result.append(delimiter);
        result.append(tokens[i]);
    }
#endif
    return result;
}

std::string StrUtil::Join(const Array<std::string>& tokens, std::string_view delimiter)
{
    if (tokens.empty()) return {};

#if NXS_HAS_CPP23_STRING_JOIN_RANGES
    std::string result;
    size_t total_size = delimiter.size() * (tokens.size() - 1);
    result.reserve(total_size + std::ranges::fold_left(tokens, size_t{0}, [](size_t sum, const std::string& token) {
        return sum + token.size();
    }));

    result.append(tokens[0]);
    for (size_t i = 1; i < tokens.size(); ++i) {
        result.append(delimiter);
        result.append(tokens[i]);
    }
    return result;
#else
    Array<std::string_view> views;
    views.reserve(tokens.size());
    for (const auto& str : tokens) {
        views.emplace_back(str);
    }
    return Join(views, delimiter);
#endif
}

std::string StrUtil::Join(const Array<std::string>::iterator& begin, const Array<std::string>::iterator& end, std::string_view delimiter)
{
    if (begin >= end) return {};
    return Join(Array<std::string>(begin, end), delimiter);
}

std::string StrUtil::Join(const Array<std::string_view>::iterator& begin, const Array<std::string_view>::iterator& end, std::string_view delimiter)
{
    if (begin >= end) return {};
    return Join(Array<std::string_view>(begin, end), delimiter);
}

std::optional<bool> StrUtil::ParseBool(const std::string_view str)
{
    const Array<std::string> trueStrings = {
        "true", "on", "yes", "1"
    };
    const Array<std::string> falseStrings = {
        "false", "off", "no", "0"
    };
    const std::string normalizedStr = ToLower(str);
    if (std::ranges::find(trueStrings, normalizedStr) != trueStrings.end()) return true;
    if (std::ranges::find(falseStrings, normalizedStr) != falseStrings.end()) return false;
    LOG_WARNING(LogStrUtil, std::format("Failed to parse the string '{}' as a boolean", str));
    return std::nullopt;
}

std::string StrUtil::SeparateCamelCase(const std::string& str, char sep, bool beginWithUpper)
{
    if (str.empty())
    {
        return {};
    }

    std::string result;
    result.reserve(str.size() + 8);

    for (size_t i = 0; i < str.size(); ++i)
    {
        const char current = str[i];
        const char previous = i > 0 ? str[i - 1] : '\0';

        const bool currentUpper = std::isupper(CAST<unsigned char>(current)) != 0;
        const bool currentDigit = std::isdigit(CAST<unsigned char>(current)) != 0;
        const bool previousLower = i > 0 && std::islower(CAST<unsigned char>(previous)) != 0;
        const bool previousUpper = i > 0 && std::isupper(CAST<unsigned char>(previous)) != 0;
        const bool previousDigit = i > 0 && std::isdigit(CAST<unsigned char>(previous)) != 0;
        const bool previousAlpha = i > 0 && std::isalpha(CAST<unsigned char>(previous)) != 0;
        const bool nextLower = i + 1 < str.size() &&
                               std::islower(CAST<unsigned char>(str[i + 1])) != 0;

        const bool boundary =
            (i > 0 && currentUpper &&
             (previousLower || previousDigit || (previousUpper && nextLower))) ||
            (i > 0 && currentDigit && previousAlpha) ||
            (i > 0 && previousDigit && std::isalpha(CAST<unsigned char>(current)) != 0);

        if (boundary)
        {
            if (!result.empty() && result.back() != sep && !IsWhitespace(result.back()))
            {
                result.push_back(sep);
            }
        }

        const bool wordStart = i == 0 || boundary ||
                               (i > 0 && (IsWhitespace(previous) || previous == '_'));

        if (wordStart && std::isalpha(CAST<unsigned char>(current)) != 0)
        {
            result.push_back(beginWithUpper ? ToUpperChar(current) : ToLowerChar(current));
        }
        else
        {
            result.push_back(current);
        }
    }

    return result;
}

std::string StrUtil::SeparateSnakeCase(const std::string& str, char sep, bool beginWithUpper)
{
    if (str.empty())
    {
        return {};
    }

    std::string result;
    result.reserve(str.size());
    bool firstWord = true;

    size_t wordBegin = 0;
    for (size_t i = 0; i <= str.size(); ++i)
    {
        if (i < str.size() && str[i] != '_')
        {
            continue;
        }

        if (i == wordBegin)
        {
            wordBegin = i + 1;
            continue;
        }

        if (!firstWord)
        {
            result.push_back(sep);
        }

        const std::string_view word(str.data() + wordBegin, i - wordBegin);
        if (!word.empty())
        {
            result.push_back(beginWithUpper ? ToUpperChar(word.front()) : ToLowerChar(word.front()));
            result.append(word.data() + 1, word.size() - 1);
            firstWord = false;
        }
        wordBegin = i + 1;
    }

    return result;
}
