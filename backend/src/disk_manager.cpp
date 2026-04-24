#include "../include/disk_manager.h"
#include "../include/user_manager.h"
#include "../include/json.hpp"
#include <iostream>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <algorithm>
#include <fstream>
#include <climits>
#include <unistd.h>

using json = nlohmann::json;

// ─── Static storage ──────────────────────────────────────────────────────────
std::vector<MountedDisk> DiskManager::mounted_disks;

// Archivo donde se persiste el estado de montaje entre reinicios del servidor
static const std::string MOUNT_STATE_FILE = "/tmp/diskfs_mount_state.json";

// ─── canonicalizePath ─────────────────────────────────────────────────────────
std::string DiskManager::canonicalizePath(const std::string& path) {
    if (path.empty()) return path;
    std::string p = path;
    if (p[0] == '~') {
        const char* home = getenv("HOME");
        if (home) p = std::string(home) + p.substr(1);
    }
    char resolved[PATH_MAX];
    if (realpath(p.c_str(), resolved)) return std::string(resolved);
    // Archivo aún no existe: resolver directorio padre
    std::filesystem::path fp(p);
    char resolvedParent[PATH_MAX];
    if (realpath(fp.parent_path().string().c_str(), resolvedParent))
        return std::string(resolvedParent) + "/" + fp.filename().string();
    // Fallback: construir desde CWD
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)))
        return (std::filesystem::path(cwd) / fp).lexically_normal().string();
    return p;
}

// ─── saveMountState ───────────────────────────────────────────────────────────
void DiskManager::saveMountState() {
    json root = json::array();
    for (const auto& disk : mounted_disks) {
        json jdisk;
        jdisk["path"]   = disk.path;
        jdisk["letter"] = std::string(1, disk.letter);
        json parts = json::array();
        for (const auto& mp : disk.partitions) {
            json jp;
            jp["status"]    = std::string(1, mp.status);
            jp["id"]        = mp.id;
            jp["type"]      = std::string(1, mp.type);
            jp["disk_path"] = mp.disk_path;
            jp["name"]      = mp.name;
            jp["start"]     = mp.start;
            jp["size"]      = mp.size;
            parts.push_back(jp);
        }
        jdisk["partitions"] = parts;
        root.push_back(jdisk);
    }
    std::ofstream ofs(MOUNT_STATE_FILE);
    if (ofs.is_open()) { ofs << root.dump(2); ofs.close(); }
}

// ─── loadMountState ───────────────────────────────────────────────────────────
void DiskManager::loadMountState() {
    std::ifstream ifs(MOUNT_STATE_FILE);
    if (!ifs.is_open()) return;
    try {
        json root = json::parse(ifs); ifs.close();
        mounted_disks.clear();
        for (const auto& jdisk : root) {
            MountedDisk disk;
            disk.path   = jdisk.value("path", "");
            std::string l = jdisk.value("letter", "A");
            disk.letter = l.empty() ? 'A' : l[0];
            if (!std::filesystem::exists(disk.path)) continue; // disco borrado
            for (const auto& jp : jdisk["partitions"]) {
                MountedPartition mp;
                std::string st = jp.value("status", "0");
                mp.status    = st.empty() ? '0' : st[0];
                mp.id        = jp.value("id", "");
                std::string ty = jp.value("type", "P");
                mp.type      = ty.empty() ? 'P' : ty[0];
                mp.disk_path = jp.value("disk_path", "");
                mp.name      = jp.value("name", "");
                mp.start     = jp.value("start", 0);
                mp.size      = jp.value("size", 0);
                disk.partitions.push_back(mp);
            }
            mounted_disks.push_back(disk);
        }
        std::cerr << "[INFO] Estado de montaje restaurado: "
                  << mounted_disks.size() << " disco(s).\n";
    } catch (...) {
        std::cerr << "[WARN] No se pudo cargar estado de montaje previo.\n";
    }
}


// ─── Private helpers ─────────────────────────────────────────────────────────
char DiskManager::nextDiskLetter() {
    char letter = 'A';
    for (const auto& d : mounted_disks)
        if (d.letter >= letter) letter = d.letter + 1;
    return letter;
}

bool DiskManager::ensureDirs(const std::string& filePath) {
    size_t pos = filePath.rfind('/');
    if (pos == std::string::npos) return true;
    std::string dir = filePath.substr(0, pos);
    if (dir.empty()) return true;
    std::string cmd = "mkdir -p \"" + dir + "\"";
    return system(cmd.c_str()) == 0;
}

// Convert fit string to char ('B', 'F', 'W')
static char parseFit(const std::string& fit) {
    std::string f = fit;
    std::transform(f.begin(), f.end(), f.begin(), ::tolower);
    if (f == "bf" || f == "b") return 'B';
    if (f == "ff" || f == "f") return 'F';
    return 'W';
}

// ─── Active partitions sorted by start offset ─────────────────────────────
static std::vector<Partition*> activeSorted(Partition ptrs[4]) {
    std::vector<Partition*> v;
    for (int i = 0; i < 4; i++)
        if (ptrs[i].part_status == '1') v.push_back(&ptrs[i]);
    std::sort(v.begin(), v.end(), [](Partition* a, Partition* b){
        return a->part_start < b->part_start;
    });
    return v;
}

struct Gap { int start, size; };

static std::vector<Gap> findGaps(Partition ptrs[4], int diskSize) {
    std::vector<Gap> gaps;
    auto active = activeSorted(ptrs);
    int pos = (int)sizeof(MBR);
    for (auto* p : active) {
        if (p->part_start > pos) gaps.push_back({pos, p->part_start - pos});
        pos = p->part_start + p->part_s;
    }
    if (pos < diskSize) gaps.push_back({pos, diskSize - pos});
    return gaps;
}

static int chooseGap(const std::vector<Gap>& gaps, int needed, char fit) {
    int best = -1;
    for (int i = 0; i < (int)gaps.size(); i++) {
        if (gaps[i].size < needed) continue;
        if (best == -1) { best = i; continue; }
        if (fit == 'F') return i;
        if (fit == 'B' && gaps[i].size < gaps[best].size) best = i;
        if (fit == 'W' && gaps[i].size > gaps[best].size) best = i;
    }
    return best;
}

// ─── mkdisk ──────────────────────────────────────────────────────────────────
void DiskManager::mkdisk(const std::map<std::string,std::string>& p) {
    if (!p.count("size") || !p.count("path")) {
        std::cout << "Error [mkdisk]: -size y -path son obligatorios.\n";
        return;
    }

    int size;
    try { size = std::stoi(p.at("size")); if (size <= 0) throw 0; }
    catch (...) { std::cout << "Error [mkdisk]: -size debe ser > 0.\n"; return; }

    std::string unit = p.count("unit") ? p.at("unit") : "m";
    std::transform(unit.begin(), unit.end(), unit.begin(), ::tolower);

    int bytes;
    if      (unit == "k") bytes = size * 1024;
    else if (unit == "m") bytes = size * 1024 * 1024;
    else if (unit == "b") bytes = size;
    else { std::cout << "Error [mkdisk]: -unit debe ser k, m o b.\n"; return; }

    char fit = 'F';
    if (p.count("fit")) fit = parseFit(p.at("fit"));

    std::string path = canonicalizePath(p.at("path"));
    ensureDirs(path);

    FILE* f = fopen(path.c_str(), "wb");
    if (!f) { std::cout << "Error [mkdisk]: No se pudo crear " << path << ".\n"; return; }

    // Fill with zeros in chunks
    char buf[4096]; memset(buf, 0, sizeof(buf));
    int remaining = bytes;
    while (remaining > 0) {
        int chunk = std::min(remaining, (int)sizeof(buf));
        fwrite(buf, 1, chunk, f);
        remaining -= chunk;
    }

    // Write MBR
    MBR mbr; memset(&mbr, 0, sizeof(MBR));
    mbr.mbr_tamano         = bytes;
    mbr.mbr_fecha_creacion = time(nullptr);
    mbr.mbr_dsk_signature  = rand() % 999999 + 1;
    mbr.dsk_fit            = fit;
    for (int i = 0; i < 4; i++) {
        mbr.mbr_partitions[i].part_status      = '0';
        mbr.mbr_partitions[i].part_type        = 'P';
        mbr.mbr_partitions[i].part_fit         = 'W';
        mbr.mbr_partitions[i].part_start       = -1;
        mbr.mbr_partitions[i].part_s           = 0;
        mbr.mbr_partitions[i].part_correlative = -1;
        memset(mbr.mbr_partitions[i].part_name, 0, 16);
        memset(mbr.mbr_partitions[i].part_id,   0, 4);
    }
    fseek(f, 0, SEEK_SET);
    fwrite(&mbr, sizeof(MBR), 1, f);
    fclose(f);

    std::cout << "Exito [mkdisk]: Disco de " << bytes << " bytes creado en " << path << ".\n";
}

// ─── rmdisk ──────────────────────────────────────────────────────────────────
void DiskManager::rmdisk(const std::map<std::string,std::string>& p) {
    if (!p.count("path")) { std::cout << "Error [rmdisk]: -path obligatorio.\n"; return; }
    std::string path = canonicalizePath(p.at("path"));

    // Paso 1: Desmontar todas las particiones del disco y destruir sesión si aplica.
    for (auto& disk : mounted_disks) {
        if (disk.path == path) {
            for (auto& mp : disk.partitions) {
                if (mp.status == '1') {
                    if (UserManager::session.active && UserManager::session.partition_id == mp.id) {
                        std::cout << "Advertencia [rmdisk]: Sesion de '"
                                  << UserManager::session.user
                                  << "' en particion " << mp.id
                                  << " destruida porque el disco fue eliminado.\n";
                        UserManager::session = ActiveSession();
                    }
                    std::cout << "Advertencia [rmdisk]: Desmontando particion " << mp.id
                              << " (" << mp.name << ") automaticamente.\n";
                    mp.status = '0';
                }
            }
        }
    }

    // Paso 2: Eliminar el archivo físico del disco
    if (::remove(path.c_str()) != 0) {
        std::cout << "Error [rmdisk]: No se pudo eliminar " << path << ".\n";
    } else {
        for (auto it = mounted_disks.begin(); it != mounted_disks.end(); ) {
            if (it->path == path) it = mounted_disks.erase(it);
            else ++it;
        }
        saveMountState();
        std::cout << "Exito [rmdisk]: Disco " << path << " eliminado.\n";
    }
}

// ─── fdisk ───────────────────────────────────────────────────────────────────
void DiskManager::fdisk(const std::map<std::string,std::string>& p) {
    if (!p.count("path")) { std::cout << "Error [fdisk]: -path obligatorio.\n"; return; }
    std::string path = canonicalizePath(p.at("path"));

    FILE* f = fopen(path.c_str(), "rb+");
    if (!f) { std::cout << "Error [fdisk]: Disco no encontrado: " << path << ".\n"; return; }

    MBR mbr;
    fseek(f, 0, SEEK_SET);
    fread(&mbr, sizeof(MBR), 1, f);

    // ── -delete ──────────────────────────────────────────────────────────────
    if (p.count("delete") && p.count("name")) {
        std::string name   = p.at("name");
        std::string delMode = p.at("delete");
        std::transform(delMode.begin(), delMode.end(), delMode.begin(), ::tolower);

        for (int i = 0; i < 4; i++) {
            if (mbr.mbr_partitions[i].part_status == '1' &&
                std::string(mbr.mbr_partitions[i].part_name) == name)
            {
                if (delMode == "full") {
                    // Overwrite partition bytes with zeros
                    char zero = '\0';
                    int pstart = mbr.mbr_partitions[i].part_start;
                    int psize  = mbr.mbr_partitions[i].part_s;
                    fseek(f, pstart, SEEK_SET);
                    char zBuf[4096]; memset(zBuf, 0, sizeof(zBuf));
                    int rem = psize;
                    while (rem > 0) {
                        int chunk = std::min(rem, (int)sizeof(zBuf));
                        fwrite(zBuf, 1, chunk, f);
                        rem -= chunk;
                    }
                }
                // Remove from MBR
                memset(&mbr.mbr_partitions[i], 0, sizeof(Partition));
                mbr.mbr_partitions[i].part_status      = '0';
                mbr.mbr_partitions[i].part_start       = -1;
                mbr.mbr_partitions[i].part_correlative = -1;
                fseek(f, 0, SEEK_SET);
                fwrite(&mbr, sizeof(MBR), 1, f);
                fclose(f);
                std::cout << "Exito [fdisk]: Particion '" << name << "' eliminada (" << delMode << ").\n";
                return;
            }
        }
        fclose(f);
        std::cout << "Error [fdisk]: Particion '" << name << "' no encontrada.\n";
        return;
    }

    // ── -add ─────────────────────────────────────────────────────────────────
    if (p.count("add") && p.count("name")) {
        std::string name = p.at("name");
        int addBytes;
        try { addBytes = std::stoi(p.at("add")); } catch(...) {
            fclose(f); std::cout << "Error [fdisk]: -add debe ser entero.\n"; return;
        }
        std::string unit = p.count("unit") ? p.at("unit") : "k";
        std::transform(unit.begin(), unit.end(), unit.begin(), ::tolower);
        int multiplier = (unit=="m") ? 1024*1024 : (unit=="b") ? 1 : 1024;
        addBytes *= multiplier;

        for (int i = 0; i < 4; i++) {
            if (mbr.mbr_partitions[i].part_status == '1' &&
                std::string(mbr.mbr_partitions[i].part_name) == name)
            {
                int newSize = mbr.mbr_partitions[i].part_s + addBytes;
                if (newSize <= 0) {
                    fclose(f);
                    std::cout << "Error [fdisk]: El resultado seria de tamano <= 0.\n";
                    return;
                }
                if (addBytes > 0) {
                    // Validate there's contiguous free space after partition
                    int end = mbr.mbr_partitions[i].part_start + mbr.mbr_partitions[i].part_s;
                    auto gaps = findGaps(mbr.mbr_partitions, mbr.mbr_tamano);
                    bool fits = false;
                    for (auto& g : gaps)
                        if (g.start == end && g.size >= addBytes) { fits = true; break; }
                    if (!fits) {
                        fclose(f);
                        std::cout << "Error [fdisk]: No hay espacio contiguo para expandir.\n";
                        return;
                    }
                }
                mbr.mbr_partitions[i].part_s = newSize;
                fseek(f, 0, SEEK_SET);
                fwrite(&mbr, sizeof(MBR), 1, f);
                fclose(f);
                std::cout << "Exito [fdisk]: Particion '" << name << "' redimensionada a "
                          << newSize << " bytes.\n";
                return;
            }
        }
        fclose(f);
        std::cout << "Error [fdisk]: Particion '" << name << "' no encontrada para -add.\n";
        return;
    }

    // ── Create partition ──────────────────────────────────────────────────────
    if (!p.count("size") || !p.count("name")) {
        fclose(f);
        std::cout << "Error [fdisk]: -size y -name son obligatorios para crear particion.\n";
        return;
    }

    int size;
    try { size = std::stoi(p.at("size")); if (size <= 0) throw 0; }
    catch (...) { fclose(f); std::cout << "Error [fdisk]: -size debe ser > 0.\n"; return; }

    std::string unit = p.count("unit") ? p.at("unit") : "k";
    std::transform(unit.begin(), unit.end(), unit.begin(), ::tolower);
    if      (unit == "k") size *= 1024;
    else if (unit == "m") size *= 1024*1024;

    std::string name = p.at("name");
    char fit  = mbr.dsk_fit; // inherit disk fit
    if (p.count("fit")) fit = parseFit(p.at("fit"));

    std::string typeStr = p.count("type") ? p.at("type") : "p";
    std::transform(typeStr.begin(), typeStr.end(), typeStr.begin(), ::tolower);
    char type = typeStr[0];
    if (type != 'p' && type != 'e' && type != 'l') {
        fclose(f); std::cout << "Error [fdisk]: -type debe ser P, E o L.\n"; return;
    }
    type = toupper(type);

    // Check for duplicate name
    auto nameExists = [&](const std::string& n) {
        for (int i = 0; i < 4; i++)
            if (mbr.mbr_partitions[i].part_status == '1' &&
                std::string(mbr.mbr_partitions[i].part_name) == n) return true;
        return false;
    };
    if (nameExists(name)) {
        fclose(f); std::cout << "Error [fdisk]: Ya existe una particion llamada '" << name << "'.\n"; return;
    }

    if (type == 'P' || type == 'E') {
        // Count primary/extended
        int count = 0;
        for (int i = 0; i < 4; i++)
            if (mbr.mbr_partitions[i].part_status == '1') count++;
        if (count >= 4) {
            fclose(f); std::cout << "Error [fdisk]: Disco lleno (max 4 particiones P+E).\n"; return;
        }
        if (type == 'E') {
            for (int i = 0; i < 4; i++)
                if (mbr.mbr_partitions[i].part_status == '1' &&
                    mbr.mbr_partitions[i].part_type == 'E') {
                    fclose(f); std::cout << "Error [fdisk]: Ya existe una particion extendida.\n"; return;
                }
        }

        auto gaps = findGaps(mbr.mbr_partitions, mbr.mbr_tamano);
        int gi = chooseGap(gaps, size, fit);
        if (gi == -1) {
            fclose(f); std::cout << "Error [fdisk]: Espacio insuficiente.\n"; return;
        }

        Partition* slot = nullptr;
        for (int i = 0; i < 4; i++)
            if (mbr.mbr_partitions[i].part_status != '1') { slot = &mbr.mbr_partitions[i]; break; }

        slot->part_status      = '1';
        slot->part_type        = type;
        slot->part_fit         = fit;
        slot->part_start       = gaps[gi].start;
        slot->part_s           = size;
        slot->part_correlative = 0;
        memset(slot->part_name, 0, 16); strncpy(slot->part_name, name.c_str(), 15);
        memset(slot->part_id,   0, 4);

        if (type == 'E') {
            // Write empty initial EBR at the start of the extended partition
            EBR ebr; memset(&ebr, 0, sizeof(EBR));
            ebr.part_mount = '0'; ebr.part_fit = fit;
            ebr.part_start = slot->part_start;
            ebr.part_s = 0; ebr.part_next = -1;
            fseek(f, slot->part_start, SEEK_SET);
            fwrite(&ebr, sizeof(EBR), 1, f);
        }

        fseek(f, 0, SEEK_SET);
        fwrite(&mbr, sizeof(MBR), 1, f);
        fclose(f);

        std::cout << "Exito [fdisk]: Particion " << (type=='P'?"Primaria":"Extendida")
                  << " '" << name << "' creada en " << path << ".\n";

    } else { // type == 'L'
        // Find the extended partition
        Partition* extPart = nullptr;
        for (int i = 0; i < 4; i++)
            if (mbr.mbr_partitions[i].part_status == '1' &&
                mbr.mbr_partitions[i].part_type == 'E')
            { extPart = &mbr.mbr_partitions[i]; break; }

        if (!extPart) {
            fclose(f); std::cout << "Error [fdisk]: No existe particion extendida.\n"; return;
        }

        // Walk EBR list to find the last EBR
        int ebrPos  = extPart->part_start;
        int lastPos = ebrPos;
        EBR ebr;
        bool firstEBR = true;

        fseek(f, ebrPos, SEEK_SET);
        fread(&ebr, sizeof(EBR), 1, f);

        if (ebr.part_mount == '1') {
            firstEBR = false;
            while (ebr.part_next != -1) {
                lastPos = ebr.part_next;
                fseek(f, lastPos, SEEK_SET);
                fread(&ebr, sizeof(EBR), 1, f);
            }
        }

        // New logical partition starts right after last EBR + its data
        int newStart;
        if (firstEBR)
            newStart = extPart->part_start;
        else
            newStart = ebr.part_start + (int)sizeof(EBR) + ebr.part_s;

        // Validate space
        int extEnd = extPart->part_start + extPart->part_s;
        if (newStart + (int)sizeof(EBR) + size > extEnd) {
            fclose(f); std::cout << "Error [fdisk]: Sin espacio en particion extendida.\n"; return;
        }

        // Write new EBR
        EBR newEBR; memset(&newEBR, 0, sizeof(EBR));
        newEBR.part_mount = '1';
        newEBR.part_fit   = fit;
        newEBR.part_start = newStart;
        newEBR.part_s     = size;
        newEBR.part_next  = -1;
        memset(newEBR.part_name, 0, 16); strncpy(newEBR.part_name, name.c_str(), 15);

        fseek(f, newStart, SEEK_SET);
        fwrite(&newEBR, sizeof(EBR), 1, f);

        // Link previous EBR
        if (!firstEBR) {
            ebr.part_next = newStart;
            fseek(f, lastPos, SEEK_SET);
            fwrite(&ebr, sizeof(EBR), 1, f);
        }

        fclose(f);
        std::cout << "Exito [fdisk]: Particion Logica '" << name << "' creada.\n";
    }
}

// ─── mount ───────────────────────────────────────────────────────────────────
void DiskManager::mount(const std::map<std::string,std::string>& p) {
    if (!p.count("path") || !p.count("name")) {
        std::cout << "Error [mount]: -path y -name obligatorios.\n"; return;
    }
    // RUTA CANONICA: garantiza que el mismo disco sea siempre el mismo key en RAM
    std::string path = canonicalizePath(p.at("path"));
    std::string name = p.at("name");

    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { std::cout << "Error [mount]: Disco no encontrado: " << path << ".\n"; return; }

    MBR mbr; fread(&mbr, sizeof(MBR), 1, f);
    fclose(f);

    // Search primary partitions
    Partition* found = nullptr;
    char foundType   = 0;
    for (int i = 0; i < 4; i++) {
        if (mbr.mbr_partitions[i].part_status == '1' &&
            std::string(mbr.mbr_partitions[i].part_name) == name)
        {
            if (mbr.mbr_partitions[i].part_type == 'E') {
                std::cout << "Error [mount]: Particion extendida no se puede montar.\n"; return;
            }
            found     = &mbr.mbr_partitions[i];
            foundType = 'P';
            break;
        }
    }

    int foundStart = 0, foundSize = 0;

    if (found) {
        foundStart = found->part_start;
        foundSize  = found->part_s;
    } else {
        // Search logical partitions
        FILE* f2 = fopen(path.c_str(), "rb");
        if (!f2) { std::cout << "Error [mount]: No se pudo reabrir disco.\n"; return; }
        MBR mbr2; fread(&mbr2, sizeof(MBR), 1, f2);
        bool ok = false;
        for (int i = 0; i < 4 && !ok; i++) {
            if (mbr2.mbr_partitions[i].part_status == '1' &&
                mbr2.mbr_partitions[i].part_type   == 'E')
            {
                int ebrPos = mbr2.mbr_partitions[i].part_start;
                while (ebrPos != -1) {
                    EBR ebr; fseek(f2, ebrPos, SEEK_SET); fread(&ebr, sizeof(EBR), 1, f2);
                    if (ebr.part_mount == '1' && std::string(ebr.part_name) == name) {
                        foundStart = ebrPos + (int)sizeof(EBR);
                        foundSize  = ebr.part_s;
                        foundType  = 'L';
                        ok = true; break;
                    }
                    ebrPos = ebr.part_next;
                }
            }
        }
        fclose(f2);
        if (!ok) {
            std::cout << "Error [mount]: Particion '" << name << "' no encontrada.\n"; return;
        }
    }

    // Locate or create disk record
    MountedDisk* disk = nullptr;
    for (auto& d : mounted_disks)
        if (d.path == path) { disk = &d; break; }
    if (!disk) {
        MountedDisk nd; nd.path = path; nd.letter = nextDiskLetter();
        mounted_disks.push_back(nd);
        disk = &mounted_disks.back();
    }

    // Check already mounted
    for (const auto& mp : disk->partitions)
        if (mp.name == name && mp.status == '1') {
            std::cout << "Error [mount]: Particion '" << name << "' ya montada (" << mp.id << ").\n"; return;
        }

    // Build ID = "26" + correlativo + letra
    int correlativo = 1;
    for (const auto& mp : disk->partitions) if (mp.status == '1') correlativo++;
    std::string id = "26" + std::to_string(correlativo) + std::string(1, disk->letter);

    MountedPartition mp;
    mp.status    = '1';
    mp.id        = id;
    mp.type      = foundType;
    mp.disk_path = path;
    mp.name      = name;
    mp.start     = foundStart;
    mp.size      = foundSize;
    disk->partitions.push_back(mp);

    // Persistir el estado en disco para sobrevivir a reinicios del servidor
    saveMountState();

    std::cout << "Exito [mount]: Particion '" << name << "' montada con ID " << id << ".\n";
}

// ─── unmount ─────────────────────────────────────────────────────────────────
void DiskManager::unmount(const std::map<std::string,std::string>& p) {
    if (!p.count("id")) { std::cout << "Error [unmount]: -id obligatorio.\n"; return; }
    std::string id = p.at("id");
    for (auto& d : mounted_disks)
        for (auto& mp : d.partitions)
            if (mp.id == id && mp.status == '1') {
                mp.status = '0';
                saveMountState();
                std::cout << "Exito [unmount]: Particion " << id << " desmontada.\n";
                return;
            }
    std::cout << "Error [unmount]: ID " << id << " no encontrado.\n";
}

// ─── mounted ─────────────────────────────────────────────────────────────────
void DiskManager::mounted() {
    std::cout << "=== Particiones Montadas ===\n";
    bool any = false;
    for (const auto& d : mounted_disks)
        for (const auto& mp : d.partitions)
            if (mp.status == '1') {
                std::cout << "ID: " << mp.id << " | Disco: " << d.path
                          << " | Nombre: " << mp.name << "\n";
                any = true;
            }
    if (!any) std::cout << "(ninguna)\n";
}

// ─── getPartitionInfo ─────────────────────────────────────────────────────────
bool DiskManager::getPartitionInfo(const std::string& id,
                                   std::string& outDiskPath,
                                   int& outStart, int& outSize) {
    for (const auto& d : mounted_disks)
        for (const auto& mp : d.partitions)
            if (mp.id == id && mp.status == '1') {
                outDiskPath = d.path;
                outStart    = mp.start;
                outSize     = mp.size;
                return true;
            }
    return false;
}
