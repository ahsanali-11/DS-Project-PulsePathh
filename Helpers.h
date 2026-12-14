#pragma once
#include <string>

using namespace std;

inline bool isBlank(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// Removes spaces, tabs and line endings from both ends of a string.
inline string trimText(const string& text) {
    int start = 0;
    int end = (int)text.size() - 1;
    while (start <= end && isBlank(text[start])) start++;
    while (end >= start && isBlank(text[end])) end--;
    return text.substr(start, end - start + 1);
}

// Safe string -> int conversion. Returns false if the text is not a whole number.
inline bool textToInt(const string& text, int& result) {
    string t = trimText(text);
    if (t.empty() || t.size() > 9) return false;

    int i = 0;
    bool negative = false;
    if (t[0] == '-') {
        negative = true;
        i = 1;
        if (t.size() == 1) return false;
    }

    int value = 0;
    for (; i < (int)t.size(); i++) {
        if (t[i] < '0' || t[i] > '9') return false;
        value = value * 10 + (t[i] - '0');
    }
    result = negative ? -value : value;
    return true;
}

// Splits "a,b,c" into parts. Only the first maxParts pieces are stored,
// but the return value is the real number of pieces, so the caller can
// check that a line has exactly the expected number of fields.
inline int splitLine(const string& line, char separator, string* parts, int maxParts) {
    int count = 0;
    int start = 0;
    while (true) {
        size_t pos = line.find(separator, start);
        string piece = (pos == string::npos) ? line.substr(start) : line.substr(start, pos - start);
        if (count < maxParts) parts[count] = trimText(piece);
        count++;
        if (pos == string::npos) break;
        start = (int)pos + 1;
    }
    return count;
}
