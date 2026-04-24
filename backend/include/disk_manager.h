#ifndef DISK_MANAGER_H
#define DISK_MANAGER_H

#include <string>
#include <vector>
#include <map>
#include <filesystem>
#include "structs.h"

struct MountedPartition {
    char        status;         // '1' mounted
    std::string id;             // e.g. "261A"
    char        type;           // 'P' or 'L'
    std::string disk_path;
    std::string name;
    int         start;
    int         size;
};

struct MountedDisk {
    std::string path;
    char        letter;
    std::vector<MountedPartition> partitions;
};

class DiskManager {
public:
    static std::vector<MountedDisk> mounted_disks;

    static void mkdisk (const std::map<std::string,std::string>& p);
    static void rmdisk (const std::map<std::string,std::string>& p);
    static void fdisk  (const std::map<std::string,std::string>& p);
    static void mount  (const std::map<std::string,std::string>& p);
    static void unmount(const std::map<std::string,std::string>& p);
    static void mounted();

    static bool getPartitionInfo(const std::string& id,
                                 std::string& outDiskPath,
                                 int& outStart,
                                 int& outSize);

    // Persistencia de estado entre reinicios del servidor
    static void saveMountState();
    static void loadMountState();

    // Normaliza una ruta a absoluta y canónica (resuelve .., symlinks, ~)
    static std::string canonicalizePath(const std::string& path);

private:
    static char   nextDiskLetter();
    static bool   ensureDirs(const std::string& filePath);
};

#endif // DISK_MANAGER_H
