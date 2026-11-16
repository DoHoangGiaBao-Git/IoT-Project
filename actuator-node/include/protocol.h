#pragma once
#include <stddef.h>
#include <string.h>
#include "logic.h"

namespace actuator {
enum class ParseResult { None, Ready, Invalid };
// Fixed buffer. Reject the entire overlong line, including a valid command suffix.
class CommandParser {
public:
    ParseResult feed(char c, Command& command) {
        if (c == '\r' || c == '\n') {
            if (overflow_) { clear(); return ParseResult::Invalid; }
            buffer_[length_] = '\0';
            char* start = buffer_;
            while (*start == ' ' || *start == '\t') ++start;
            size_t size = strlen(start);
            while (size && (start[size - 1] == ' ' || start[size - 1] == '\t')) start[--size] = '\0';
            ParseResult result = ParseResult::Ready;
            if (!size) result = ParseResult::None;
            else if (strcmp(start, "ALARM") == 0) command = Command::Alarm;
            else if (strcmp(start, "RESET") == 0) command = Command::Reset;
            else if (strcmp(start, "STATUS") == 0) command = Command::Status;
            else result = ParseResult::Invalid;
            clear();
            return result;
        }
        if (length_ == sizeof(buffer_) - 1 || c == '\0') overflow_ = true;
        else if (!overflow_) buffer_[length_++] = (c >= 'a' && c <= 'z') ? c - 'a' + 'A' : c;
        return ParseResult::None;
    }
private:
    void clear() { length_ = 0; overflow_ = false; }
    char buffer_[32]{};
    size_t length_ = 0;
    bool overflow_ = false;
};
}  // namespace actuator
