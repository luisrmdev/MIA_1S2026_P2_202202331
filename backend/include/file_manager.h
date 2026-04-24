#ifndef FILE_MANAGER_H
#define FILE_MANAGER_H

#include <string>
#include <map>
#include <vector>
#include "structs.h"
#include "../include/json.hpp"

using json = nlohmann::json;

class FileManager {
public:
    // Core FS commands
    static void        mkdir  (const std::map<std::string,std::string>& p);
    static void        mkfile (const std::map<std::string,std::string>& p);
    static std::string cat    (const std::map<std::string,std::string>& p);
    static void        rep    (const std::map<std::string,std::string>& p);

    // Proyecto 2 new commands
    static void        remove    (const std::map<std::string,std::string>& p);
    static void        rename    (const std::map<std::string,std::string>& p);
    static void        copy      (const std::map<std::string,std::string>& p);
    static void        move      (const std::map<std::string,std::string>& p);
    static void        find      (const std::map<std::string,std::string>& p);
    static void        chmod     (const std::map<std::string,std::string>& p);
    static void        chown     (const std::map<std::string,std::string>& p);
    static void        loss      (const std::map<std::string,std::string>& p);
    static void        journaling(const std::map<std::string,std::string>& p);

    // API helpers for the frontend explorer
    static json buildTree(const std::string& diskPath, int partStart, int inodeIdx, int depth=0);
    static json listDir  (const std::string& diskPath, int partStart, const std::string& path);
    static std::string readFile(const std::string& diskPath, int partStart, const std::string& path);
    static json getJournalingJson(const std::string& id);

    // Low-level helpers (used by file_system.cpp too)
    static int  allocInode(const std::string& diskPath, int partStart, char type, int perm);
    static int  allocBlock(const std::string& diskPath, int partStart);

private:
    // Path utilities
    static std::vector<std::string> splitPath(const std::string& path);
    static int findInodeByPath(const std::string& path,
                               const std::string& diskPath, int partStart);

    // Directory manipulation
    static void createEntryInDir(int parentInodeIdx, const std::string& name,
                                 const std::string& diskPath, int partStart,
                                 bool isFile);
    static void createParentDirs(const std::string& path,
                                 const std::string& diskPath, int partStart);

    // File content I/O
    static void        writeFileContent(int inodeIdx, const std::string& content,
                                        const std::string& diskPath, int partStart);
    static std::string readFileContent (int inodeIdx,
                                        const std::string& diskPath, int partStart);

    // Indirect block helpers
    static int  writeIndirect      (const std::string& content, int& ci, int& bl,
                                    const std::string& dp, int ps, int ptrIdx);
    static int  writeDoubleIndirect(const std::string& content, int& ci, int& bl,
                                    const std::string& dp, int ps, int ptrIdx);
    static int  writeTripleIndirect(const std::string& content, int& ci, int& bl,
                                    const std::string& dp, int ps, int ptrIdx);
    static void readIndirect      (FILE* f, int ptrIdx, int bStart,
                                   std::string& out, int& rem);
    static void readDoubleIndirect(FILE* f, int ptrIdx, int bStart,
                                   std::string& out, int& rem);
    static void readTripleIndirect(FILE* f, int ptrIdx, int bStart,
                                   std::string& out, int& rem);

    // Permission check: 'R' read, 'W' write, 'X' execute
    static bool hasPermission(const Inode& inode, char perm);

    // Recursive remove helper
    static void removeInode(int inodeIdx, const std::string& diskPath, int partStart);

    // Wildcard matching for find
    static bool matchWildcard(const std::string& pattern, const std::string& name);
    static void findRecursive(int inodeIdx, const std::string& currentPath,
                              const std::string& pattern,
                              const std::string& diskPath, int partStart,
                              std::vector<std::string>& results);

    // Report generators (carry-over from P1)
    static void        runDot(const std::string& dotContent, const std::string& outPath);
    static std::string dotMBR       (const std::string& diskPath);
    static std::string dotDisk      (const std::string& diskPath);
    static std::string dotSuperblock(const std::string& diskPath, int partStart);
    static std::string dotInode     (const std::string& diskPath, int partStart);
    static std::string dotBlock     (const std::string& diskPath, int partStart);
    static std::string dotBmInode   (const std::string& diskPath, int partStart);
    static std::string dotBmBlock   (const std::string& diskPath, int partStart);
    static std::string dotTree      (const std::string& diskPath, int partStart);
    static std::string dotJournaling(const std::string& diskPath, int partStart);
    static std::string dotFile      (const std::string& diskPath, int partStart,
                                     const std::string& filePath);
    static std::string dotLs        (const std::string& diskPath, int partStart,
                                     const std::string& dirPath);
};

#endif // FILE_MANAGER_H
