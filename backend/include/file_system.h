#ifndef FILE_SYSTEM_H
#define FILE_SYSTEM_H

#include <string>
#include <map>
#include "structs.h"

class FileSystem {
public:
    static void mkfs(const std::map<std::string,std::string>& p);

    // EXT3 journaling helper — no-op when partition is EXT2
    static void writeJournalEntry(const std::string& diskPath, int partStart,
                                  const char* operation,
                                  const char* path,
                                  const char* content);
};

#endif // FILE_SYSTEM_H
