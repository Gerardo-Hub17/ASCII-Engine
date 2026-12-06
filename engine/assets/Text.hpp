#pragma once

#include <cstdlib>
#include <string>
#include <vector>

namespace ASCIIEngine {

// Utilidades minimas para los formatos de texto del motor.
// Divide el texto en lineas y cada linea en palabras; '#' inicia un comentario.
class LineReader {
public:
    explicit LineReader(const std::string& text) : text_(text) {}

    bool next(std::vector<std::string>& words) {
        while (pos_ < text_.size()) {
            size_t end = text_.find('\n', pos_);
            if (end == std::string::npos)
                end = text_.size();

            words.clear();
            std::string word;

            for (size_t i = pos_; i < end; ++i) {
                char c = text_[i];

                if (c == '#' && word.empty())
                    break;

                if (c == ' ' || c == '\t' || c == '\r') {
                    if (!word.empty()) {
                        words.push_back(word);
                        word.clear();
                    }
                } else {
                    word += c;
                }
            }

            if (!word.empty())
                words.push_back(word);

            pos_ = end + 1;
            ++line_;

            if (!words.empty())
                return true;
        }

        return false;
    }

    int line() const { return line_; }

private:
    const std::string& text_;
    size_t pos_ = 0;
    int line_ = 0;
};

inline float toFloat(const std::vector<std::string>& w, size_t i, float fallback = 0.0f) {
    if (i >= w.size())
        return fallback;

    char* end = nullptr;
    float v = std::strtof(w[i].c_str(), &end);
    return end == w[i].c_str() ? fallback : v;
}

}
