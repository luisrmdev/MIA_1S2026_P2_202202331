#ifndef USER_MANAGER_H
#define USER_MANAGER_H

#include <string>
#include <map>
#include "structs.h"

struct ActiveSession {
    bool        active  = false;
    int         uid     = 0;
    int         gid     = 0;
    std::string user;
    std::string group;
    std::string partition_id;  // e.g. "261A"
};

class UserManager {
public:
    static ActiveSession session;

    static void login(const std::map<std::string,std::string>& params);
    static void logout();
    static void mkgrp(const std::map<std::string,std::string>& params);
    static void rmgrp(const std::map<std::string,std::string>& params);
    static void mkusr(const std::map<std::string,std::string>& params);
    static void rmusr(const std::map<std::string,std::string>& params);
    static void chgrp(const std::map<std::string,std::string>& params);

    // Helpers used by other modules
    static std::string readUsersFile(const std::string& diskPath, int partStart);
    static void        writeUsersFile(const std::string& diskPath, int partStart, const std::string& content);
};

#endif // USER_MANAGER_H
