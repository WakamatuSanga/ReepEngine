#pragma once

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ReepEngine {

class GltfBinaryLayoutReader {
public:
    static constexpr uint32_t kByteComponent = 5120;
    static constexpr uint32_t kUnsignedByteComponent = 5121;
    static constexpr uint32_t kShortComponent = 5122;
    static constexpr uint32_t kUnsignedShortComponent = 5123;
    static constexpr uint32_t kUnsignedIntComponent = 5125;
    static constexpr uint32_t kFloatComponent = 5126;

    struct GltfBufferData {
        std::string uri;
    };

    struct GltfBufferViewData {
        int buffer = 0;
        size_t byteOffset = 0;
        size_t byteLength = 0;
        size_t byteStride = 0;
    };

    struct GltfAccessorData {
        int bufferView = -1;
        size_t byteOffset = 0;
        uint32_t componentType = 0;
        size_t count = 0;
        std::string type;
    };

    explicit GltfBinaryLayoutReader(const std::string& source) : source_(source) {}

protected:
    bool ParseBuffers(std::vector<GltfBufferData>& buffers) {
        if (!Consume('[')) {
            return false;
        }

        while (true) {
            SkipWhitespace();
            if (Consume(']')) {
                return true;
            }

            GltfBufferData buffer{};
            if (!ParseBuffer(buffer)) {
                return false;
            }
            buffers.push_back(std::move(buffer));

            SkipWhitespace();
            if (Consume(']')) {
                return true;
            }
            if (!Consume(',')) {
                return false;
            }
        }
    }

    bool ParseBuffer(GltfBufferData& buffer) {
        if (!Consume('{')) {
            return false;
        }

        while (true) {
            SkipWhitespace();
            if (Consume('}')) {
                return true;
            }

            std::string key;
            if (!ParseString(key) || !Consume(':')) {
                return false;
            }

            if (key == "uri") {
                if (!ParseString(buffer.uri)) {
                    return false;
                }
            } else {
                if (!SkipValue()) {
                    return false;
                }
            }

            SkipWhitespace();
            if (Consume('}')) {
                return true;
            }
            if (!Consume(',')) {
                return false;
            }
        }
    }

    bool ParseBufferViews(std::vector<GltfBufferViewData>& bufferViews) {
        if (!Consume('[')) {
            return false;
        }

        while (true) {
            SkipWhitespace();
            if (Consume(']')) {
                return true;
            }

            GltfBufferViewData bufferView{};
            if (!ParseBufferView(bufferView)) {
                return false;
            }
            bufferViews.push_back(bufferView);

            SkipWhitespace();
            if (Consume(']')) {
                return true;
            }
            if (!Consume(',')) {
                return false;
            }
        }
    }

    bool ParseBufferView(GltfBufferViewData& bufferView) {
        if (!Consume('{')) {
            return false;
        }

        while (true) {
            SkipWhitespace();
            if (Consume('}')) {
                return true;
            }

            std::string key;
            if (!ParseString(key) || !Consume(':')) {
                return false;
            }

            if (key == "buffer") {
                if (!ParseInt(bufferView.buffer)) {
                    return false;
                }
            } else if (key == "byteOffset") {
                if (!ParseSize(bufferView.byteOffset)) {
                    return false;
                }
            } else if (key == "byteLength") {
                if (!ParseSize(bufferView.byteLength)) {
                    return false;
                }
            } else if (key == "byteStride") {
                if (!ParseSize(bufferView.byteStride)) {
                    return false;
                }
            } else {
                if (!SkipValue()) {
                    return false;
                }
            }

            SkipWhitespace();
            if (Consume('}')) {
                return true;
            }
            if (!Consume(',')) {
                return false;
            }
        }
    }

    bool ParseAccessors(std::vector<GltfAccessorData>& accessors) {
        if (!Consume('[')) {
            return false;
        }

        while (true) {
            SkipWhitespace();
            if (Consume(']')) {
                return true;
            }

            GltfAccessorData accessor{};
            if (!ParseAccessor(accessor)) {
                return false;
            }
            accessors.push_back(std::move(accessor));

            SkipWhitespace();
            if (Consume(']')) {
                return true;
            }
            if (!Consume(',')) {
                return false;
            }
        }
    }

    bool ParseAccessor(GltfAccessorData& accessor) {
        if (!Consume('{')) {
            return false;
        }

        while (true) {
            SkipWhitespace();
            if (Consume('}')) {
                return true;
            }

            std::string key;
            if (!ParseString(key) || !Consume(':')) {
                return false;
            }

            if (key == "bufferView") {
                if (!ParseInt(accessor.bufferView)) {
                    return false;
                }
            } else if (key == "byteOffset") {
                if (!ParseSize(accessor.byteOffset)) {
                    return false;
                }
            } else if (key == "componentType") {
                size_t componentType = 0;
                if (!ParseSize(componentType)) {
                    return false;
                }
                accessor.componentType = static_cast<uint32_t>(componentType);
            } else if (key == "count") {
                if (!ParseSize(accessor.count)) {
                    return false;
                }
            } else if (key == "type") {
                if (!ParseString(accessor.type)) {
                    return false;
                }
            } else {
                if (!SkipValue()) {
                    return false;
                }
            }

            SkipWhitespace();
            if (Consume('}')) {
                return true;
            }
            if (!Consume(',')) {
                return false;
            }
        }
    }

    bool ParseString(std::string& outValue) {
        SkipWhitespace();
        if (cursor_ >= source_.size() || source_[cursor_] != '"') {
            return false;
        }

        ++cursor_;
        std::ostringstream builder;
        while (cursor_ < source_.size()) {
            char ch = source_[cursor_++];
            if (ch == '\\') {
                if (cursor_ >= source_.size()) {
                    return false;
                }
                char escaped = source_[cursor_++];
                switch (escaped) {
                case '"': builder << '"'; break;
                case '\\': builder << '\\'; break;
                case '/': builder << '/'; break;
                case 'b': builder << '\b'; break;
                case 'f': builder << '\f'; break;
                case 'n': builder << '\n'; break;
                case 'r': builder << '\r'; break;
                case 't': builder << '\t'; break;
                default: return false;
                }
                continue;
            }

            if (ch == '"') {
                outValue = builder.str();
                return true;
            }
            builder << ch;
        }
        return false;
    }

    bool ParseInt(int& outValue) {
        SkipWhitespace();
        const char* begin = source_.c_str() + cursor_;
        char* end = nullptr;
        long value = std::strtol(begin, &end, 10);
        if (end == begin) {
            return false;
        }
        cursor_ = static_cast<size_t>(end - source_.c_str());
        outValue = static_cast<int>(value);
        return true;
    }

    bool ParseSize(size_t& outValue) {
        SkipWhitespace();
        const char* begin = source_.c_str() + cursor_;
        char* end = nullptr;
        unsigned long long value = std::strtoull(begin, &end, 10);
        if (end == begin) {
            return false;
        }
        cursor_ = static_cast<size_t>(end - source_.c_str());
        outValue = static_cast<size_t>(value);
        return true;
    }

    bool ParseNumberToken() {
        SkipWhitespace();
        const char* begin = source_.c_str() + cursor_;
        char* end = nullptr;
        std::strtod(begin, &end);
        if (end == begin) {
            return false;
        }
        cursor_ = static_cast<size_t>(end - source_.c_str());
        return true;
    }

    bool SkipValue() {
        SkipWhitespace();
        if (cursor_ >= source_.size()) {
            return false;
        }

        char ch = source_[cursor_];
        if (ch == '"') {
            std::string ignored;
            return ParseString(ignored);
        }
        if (ch == '{') {
            ++cursor_;
            while (true) {
                SkipWhitespace();
                if (Consume('}')) {
                    return true;
                }
                std::string key;
                if (!ParseString(key) || !Consume(':') || !SkipValue()) {
                    return false;
                }
                SkipWhitespace();
                if (Consume('}')) {
                    return true;
                }
                if (!Consume(',')) {
                    return false;
                }
            }
        }
        if (ch == '[') {
            ++cursor_;
            while (true) {
                SkipWhitespace();
                if (Consume(']')) {
                    return true;
                }
                if (!SkipValue()) {
                    return false;
                }
                SkipWhitespace();
                if (Consume(']')) {
                    return true;
                }
                if (!Consume(',')) {
                    return false;
                }
            }
        }
        if (std::isdigit(static_cast<unsigned char>(ch)) || ch == '-' || ch == '+') {
            return ParseNumberToken();
        }
        if (source_.compare(cursor_, 4, "true") == 0) {
            cursor_ += 4;
            return true;
        }
        if (source_.compare(cursor_, 5, "false") == 0) {
            cursor_ += 5;
            return true;
        }
        if (source_.compare(cursor_, 4, "null") == 0) {
            cursor_ += 4;
            return true;
        }
        return false;
    }

    bool Consume(char expected) {
        SkipWhitespace();
        if (cursor_ >= source_.size() || source_[cursor_] != expected) {
            return false;
        }
        ++cursor_;
        return true;
    }

    void SkipWhitespace() {
        while (cursor_ < source_.size() && std::isspace(static_cast<unsigned char>(source_[cursor_]))) {
            ++cursor_;
        }
    }

    const std::string& source_;
    size_t cursor_ = 0;
};

} // namespace ReepEngine
