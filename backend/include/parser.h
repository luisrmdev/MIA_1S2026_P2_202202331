#ifndef PARSER_H
#define PARSER_H

#include <string>
#include <map>

struct Command {
    std::string name;
    std::map<std::string, std::string> params;
};

class Parser {
public:
    static Command parse(const std::string& input);
private:
    static std::string toLower(const std::string& s);
    static std::string trim(const std::string& s);
};

#endif // PARSER_H
