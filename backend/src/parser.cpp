#include "../include/parser.h"
#include <regex>
#include <algorithm>

std::string Parser::toLower(const std::string& s) {
    std::string r = s;
    std::transform(r.begin(), r.end(), r.begin(), ::tolower);
    return r;
}

std::string Parser::trim(const std::string& s) {
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

Command Parser::parse(const std::string& input) {
    Command cmd;
    std::string line = trim(input);

    if (line.empty() || line[0] == '#') {
        cmd.name = "comment";
        return cmd;
    }

    // Extract command name (first token)
    size_t sp = line.find_first_of(" \t");
    cmd.name = toLower(line.substr(0, sp));
    if (sp == std::string::npos) return cmd;

    std::string rest = line.substr(sp);

    // Match -key or -key=value (value may be quoted)
    // Handles: -key, -key=val, -key="val with spaces"
    std::regex re(R"(-([a-zA-Z0-9_]+)(?:=(?:\"([^\"]*)\"|([^\s\"]+)))?)");
    auto it  = std::sregex_iterator(rest.begin(), rest.end(), re);
    auto end = std::sregex_iterator();

    for (; it != end; ++it) {
        std::smatch m = *it;
        std::string key = toLower(m[1].str());
        std::string val;
        if (m[2].matched)       val = m[2].str(); // quoted
        else if (m[3].matched)  val = m[3].str(); // unquoted
        cmd.params[key] = val;
    }

    return cmd;
}
