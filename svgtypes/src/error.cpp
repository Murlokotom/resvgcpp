// Port of svgtypes/src/error.rs

#include "error.hpp"
#include <sstream>

namespace svgtypes {

std::string to_string(const Error& e) {
    std::ostringstream f;
    switch (e.kind) {
        case Error::Kind::UnexpectedEndOfStream:
            f << "unexpected end of stream";
            break;
        case Error::Kind::UnexpectedData:
            f << "unexpected data at position " << e.pos;
            break;
        case Error::Kind::InvalidValue:
            f << "invalid value";
            break;
        case Error::Kind::InvalidIdent:
            f << "invalid ident";
            break;
        case Error::Kind::InvalidChar: {
            // chars: [actual, expected...]
            std::string expected;
            for (size_t i = 1; i < e.chars.size(); ++i) {
                if (i > 1) expected += "', '";
                expected += std::string(1, (char)e.chars[i]);
            }
            char actual = e.chars.empty() ? '?' : (char)e.chars[0];
            f << "expected '" << expected << "' not '" << actual << "' at position " << e.pos;
            break;
        }
        case Error::Kind::InvalidString: {
            // strings: [actual, expected...]
            std::string expected;
            for (size_t i = 1; i < e.strings.size(); ++i) {
                if (i > 1) expected += "', '";
                expected += e.strings[i];
            }
            std::string actual = e.strings.empty() ? std::string("?") : e.strings[0];
            f << "expected '" << expected << "' not '" << actual << "' at position " << e.pos;
            break;
        }
        case Error::Kind::InvalidNumber:
            f << "invalid number at position " << e.pos;
            break;
    }
    return f.str();
}

} // namespace svgtypes