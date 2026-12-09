#pragma once

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

namespace ReepEngine {

class JsonTextCursor {
protected:
    explicit JsonTextCursor(std::string_view source) : source_(source) {}

    void SkipWhitespace() {
        while (position_ < source_.size() &&
            std::isspace(static_cast<unsigned char>(source_[position_]))) {
            ++position_;
        }
    }

    bool Consume(char expected) {
        SkipWhitespace();
        if (position_ >= source_.size() || source_[position_] != expected) {
            return false;
        }
        ++position_;
        return true;
    }

    bool ConsumeKeyword(const std::string_view& keyword) {
        SkipWhitespace();
        if (source_.substr(position_, keyword.size()) != keyword) {
            return false;
        }
        position_ += keyword.size();
        return true;
    }

    bool SkipUnicodeEscape() {
        if (position_ + 4 > source_.size()) {
            return false;
        }
        for (int count = 0; count < 4; ++count) {
            if (!std::isxdigit(static_cast<unsigned char>(source_[position_ + count]))) {
                return false;
            }
        }
        position_ += 4;
        return true;
    }

    bool ParseString(std::string& value) {
        value.clear();
        if (!Consume('"')) {
            return false;
        }

        while (position_ < source_.size()) {
            const char ch = source_[position_++];
            if (ch == '"') {
                return true;
            }
            if (ch != '\\') {
                value.push_back(ch);
                continue;
            }
            if (position_ >= source_.size()) {
                return false;
            }

            const char escaped = source_[position_++];
            switch (escaped) {
            case '"':
            case '\\':
            case '/':
                value.push_back(escaped);
                break;
            case 'b':
                value.push_back('\b');
                break;
            case 'f':
                value.push_back('\f');
                break;
            case 'n':
                value.push_back('\n');
                break;
            case 'r':
                value.push_back('\r');
                break;
            case 't':
                value.push_back('\t');
                break;
            case 'u':
                if (!SkipUnicodeEscape()) {
                    return false;
                }
                value.push_back('?');
                break;
            default:
                return false;
            }
        }
        return false;
    }

    std::string_view source_;
    std::size_t position_ = 0;
};

} // namespace ReepEngine
