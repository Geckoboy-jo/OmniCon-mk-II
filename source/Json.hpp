#pragma once

#include <cctype>
#include <charconv>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace omnicon_json {

struct JsonValue {
  enum class Kind { Null, Bool, Number, String, Object, Array };
  Kind kind = Kind::Null;
  bool boolean = false;
  double number = 0.0;
  std::string str;
  std::vector<std::pair<std::string, JsonValue>> object;
  std::vector<JsonValue> array;

  const JsonValue *find(const std::string &key) const {
    if (kind != Kind::Object)
      return nullptr;
    for (const auto &kv : object)
      if (kv.first == key)
        return &kv.second;
    return nullptr;
  }
};

class JsonParser {
public:
  explicit JsonParser(const std::string &text) : s_(text) {}

  bool parse(JsonValue &out) {
    skipWs();
    if (!parseValue(out))
      return false;
    skipWs();
    return pos_ == s_.size();
  }

private:
  const std::string &s_;
  size_t pos_ = 0;

  void skipWs() {
    while (pos_ < s_.size() &&
           std::isspace(static_cast<unsigned char>(s_[pos_])))
      ++pos_;
  }

  bool consume(char c) {
    if (pos_ < s_.size() && s_[pos_] == c) {
      ++pos_;
      return true;
    }
    return false;
  }

  bool parseValue(JsonValue &out) {
    skipWs();
    if (pos_ >= s_.size())
      return false;
    const char c = s_[pos_];
    if (c == '{')
      return parseObject(out);
    if (c == '[')
      return parseArray(out);
    if (c == '"') {
      out.kind = JsonValue::Kind::String;
      return parseString(out.str);
    }
    if (c == 't')
      return parseLiteral("true", out, JsonValue::Kind::Bool, true);
    if (c == 'f')
      return parseLiteral("false", out, JsonValue::Kind::Bool, false);
    if (c == 'n')
      return parseLiteral("null", out, JsonValue::Kind::Null, false);
    if (c == '-' || std::isdigit(static_cast<unsigned char>(c)))
      return parseNumber(out);
    return false;
  }

  bool parseLiteral(const char *word, JsonValue &out, JsonValue::Kind kind,
                    bool boolean) {
    const size_t len = std::strlen(word);
    if (s_.compare(pos_, len, word) != 0)
      return false;
    pos_ += len;
    out.kind = kind;
    out.boolean = boolean;
    return true;
  }

  bool parseNumber(JsonValue &out) {
    const size_t start = pos_;
    if (pos_ < s_.size() && s_[pos_] == '-')
      ++pos_;
    while (pos_ < s_.size() &&
           (std::isdigit(static_cast<unsigned char>(s_[pos_])) ||
            s_[pos_] == '.' || s_[pos_] == 'e' || s_[pos_] == 'E' ||
            s_[pos_] == '+' || s_[pos_] == '-'))
      ++pos_;
    if (pos_ == start)
      return false;
    try {
      size_t used = 0;
      const std::string number = s_.substr(start, pos_ - start);
      out.number = std::stod(number, &used);
      if (used != number.size())
        return false;
    } catch (const std::invalid_argument &) {
      return false;
    } catch (const std::out_of_range &) {
      return false;
    }
    out.kind = JsonValue::Kind::Number;
    return true;
  }

  bool parseString(std::string &out) {
    if (!consume('"'))
      return false;
    out.clear();
    while (pos_ < s_.size()) {
      const char c = s_[pos_++];
      if (c == '"')
        return true;
      if (c == '\\') {
        if (pos_ >= s_.size())
          return false;
        const char esc = s_[pos_++];
        switch (esc) {
        case '"':
          out += '"';
          break;
        case '\\':
          out += '\\';
          break;
        case '/':
          out += '/';
          break;
        case 'b':
          out += '\b';
          break;
        case 'f':
          out += '\f';
          break;
        case 'n':
          out += '\n';
          break;
        case 'r':
          out += '\r';
          break;
        case 't':
          out += '\t';
          break;
        case 'u': {
          if (pos_ + 4 > s_.size())
            return false;
          unsigned code = 0;
          for (int i = 0; i < 4; ++i) {
            const char h = s_[pos_++];
            code <<= 4;
            if (h >= '0' && h <= '9')
              code |= h - '0';
            else if (h >= 'a' && h <= 'f')
              code |= h - 'a' + 10;
            else if (h >= 'A' && h <= 'F')
              code |= h - 'A' + 10;
            else
              return false;
          }
          if (code >= 0xD800 && code <= 0xDBFF && pos_ + 6 <= s_.size() &&
              s_.compare(pos_, 2, "\\u") == 0) {
            unsigned low = 0;
            const char *begin = s_.data() + pos_ + 2;
            const auto parsed = std::from_chars(begin, begin + 4, low, 16);
            if (parsed.ec == std::errc{} && parsed.ptr == begin + 4 &&
                low >= 0xDC00 && low <= 0xDFFF) {
              pos_ += 6;
              code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
            }
          }
          if (code < 0x80) {
            out += static_cast<char>(code);
          } else if (code < 0x800) {
            out += static_cast<char>(0xC0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3F));
          } else if (code >= 0xD800 && code <= 0xDFFF) {
            out += '?';
          } else if (code < 0x10000) {
            out += static_cast<char>(0xE0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
          } else {
            out += static_cast<char>(0xF0 | (code >> 18));
            out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
          }
          break;
        }
        default:
          return false;
        }
      } else {
        out += c;
      }
    }
    return false;
  }

  bool parseObject(JsonValue &out) {
    if (!consume('{'))
      return false;
    out.kind = JsonValue::Kind::Object;
    out.object.clear();
    skipWs();
    if (consume('}'))
      return true;
    while (true) {
      skipWs();
      std::string key;
      if (!parseString(key))
        return false;
      skipWs();
      if (!consume(':'))
        return false;
      JsonValue value;
      if (!parseValue(value))
        return false;
      out.object.emplace_back(std::move(key), std::move(value));
      skipWs();
      if (consume('}'))
        return true;
      if (!consume(','))
        return false;
    }
  }

  bool parseArray(JsonValue &out) {
    if (!consume('['))
      return false;
    out.kind = JsonValue::Kind::Array;
    out.array.clear();
    skipWs();
    if (consume(']'))
      return true;
    while (true) {
      JsonValue value;
      if (!parseValue(value))
        return false;
      out.array.push_back(std::move(value));
      skipWs();
      if (consume(']'))
        return true;
      if (!consume(','))
        return false;
    }
  }
};

} // namespace omnicon_json
