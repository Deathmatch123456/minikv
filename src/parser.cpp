#include "minikv/parser.hpp"

namespace minikv {

ParseResult parse_command(const std::string& line) {
    ParseResult result;
    std::string token;
    bool in_quotes = false;
    bool token_started = false;
    bool escaped = false;

    for (char ch : line) {
        if (escaped) {
            if (ch != '"' && ch != '\\') {
                result.error = "only quote and backslash may be escaped";
                return result;
            }
            token.push_back(ch);
            escaped = false;
            token_started = true;
        } else if (in_quotes && ch == '\\') {
            escaped = true;
        } else if (ch == '"') {
            in_quotes = !in_quotes;
            token_started = true;
        } else if (!in_quotes && (ch == ' ' || ch == '\t' || ch == '\r')) {
            if (token_started) {
                result.tokens.push_back(std::move(token));
                token.clear();
                token_started = false;
            }
        } else {
            token.push_back(ch);
            token_started = true;
        }
    }

    if (escaped || in_quotes) {
        result.error = escaped ? "unfinished escape sequence" : "unclosed quote";
        return result;
    }
    if (token_started) {
        result.tokens.push_back(std::move(token));
    }
    return result;
}

}  // namespace minikv
