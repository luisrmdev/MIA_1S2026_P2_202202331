#include "../include/user_manager.h"
#include "../include/disk_manager.h"
#include "../include/file_system.h"
#include <iostream>
#include <sstream>
#include <vector>
#include <cstring>
#include <algorithm>
#include <ctime>

ActiveSession UserManager::session;

// ─── Internal helpers ────────────────────────────────────────────────────────
static int findUsersInode(FILE* f, const Superblock& sb) {
    Inode rootInode;
    fseek(f, sb.s_inode_start, SEEK_SET);
    fread(&rootInode, sizeof(Inode), 1, f);

    for (int i = 0; i < 12; i++) {
        if (rootInode.i_block[i] == -1) continue;
        FolderBlock fb;
        fseek(f, sb.s_block_start + rootInode.i_block[i] * 64, SEEK_SET);
        fread(&fb, sizeof(FolderBlock), 1, f);
        for (int j = 0; j < 4; j++) {
            if (fb.b_content[j].b_inodo != -1 &&
                strcmp(fb.b_content[j].b_name, "users.txt") == 0)
                return fb.b_content[j].b_inodo;
        }
    }
    return -1;
}

std::string UserManager::readUsersFile(const std::string& diskPath, int partStart) {
    FILE* f = fopen(diskPath.c_str(), "rb");
    if (!f) return "";

    Superblock sb; fseek(f, partStart, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    int uidx = findUsersInode(f, sb);
    if (uidx == -1) { fclose(f); return ""; }

    Inode ui; fseek(f, sb.s_inode_start + uidx * sizeof(Inode), SEEK_SET);
    fread(&ui, sizeof(Inode), 1, f);

    std::string content;
    int left = ui.i_s;
    for (int i = 0; i < 12 && left > 0; i++) {
        if (ui.i_block[i] == -1) continue;
        FileBlock fb; fseek(f, sb.s_block_start + ui.i_block[i] * 64, SEEK_SET);
        fread(&fb, sizeof(FileBlock), 1, f);
        int chunk = std::min(64, left);
        content.append(fb.b_content, chunk);
        left -= chunk;
    }
    fclose(f);
    return content;
}

void UserManager::writeUsersFile(const std::string& diskPath, int partStart,
                                 const std::string& content) {
    FILE* f = fopen(diskPath.c_str(), "rb+");
    if (!f) return;

    Superblock sb; fseek(f, partStart, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    int uidx = findUsersInode(f, sb);
    if (uidx == -1) { fclose(f); return; }

    Inode ui; fseek(f, sb.s_inode_start + uidx * sizeof(Inode), SEEK_SET);
    fread(&ui, sizeof(Inode), 1, f);

    ui.i_s = (int)content.size();
    ui.i_mtime = time(nullptr);

    int blocksNeeded = ((int)content.size() + 63) / 64;
    if (blocksNeeded == 0) blocksNeeded = 1;

    int ci = 0;
    for (int i = 0; i < blocksNeeded && i < 12; i++) {
        if (ui.i_block[i] == -1) {
            // Allocate block
            if (sb.s_free_blocks_count <= 0) break;
            int bidx = sb.s_first_blo;
            char one = '1';
            fseek(f, sb.s_bm_block_start + bidx, SEEK_SET);
            fwrite(&one, 1, 1, f);
            sb.s_free_blocks_count--;
            // advance first_blo
            char byte; sb.s_first_blo++;
            for (int k = bidx+1; k < sb.s_blocks_count; k++) {
                fseek(f, sb.s_bm_block_start + k, SEEK_SET);
                fread(&byte, 1, 1, f);
                if (byte == '0') { sb.s_first_blo = k; break; }
            }
            ui.i_block[i] = bidx;
        }
        FileBlock fb; memset(fb.b_content, 0, 64);
        int chunk = std::min(64, (int)content.size() - ci);
        if (chunk > 0) memcpy(fb.b_content, content.c_str() + ci, chunk);
        ci += chunk;
        fseek(f, sb.s_block_start + ui.i_block[i] * 64, SEEK_SET);
        fwrite(&fb, sizeof(FileBlock), 1, f);
    }

    fseek(f, sb.s_inode_start + uidx * sizeof(Inode), SEEK_SET);
    fwrite(&ui, sizeof(Inode), 1, f);
    fseek(f, partStart, SEEK_SET);
    fwrite(&sb, sizeof(Superblock), 1, f);
    fclose(f);
}

// ─── Parse helpers ────────────────────────────────────────────────────────────
static std::vector<std::string> splitCSV(const std::string& line) {
    std::vector<std::string> tokens;
    std::stringstream ss(line);
    std::string tok;
    while (std::getline(ss, tok, ',')) tokens.push_back(tok);
    return tokens;
}

static bool userExists(const std::string& content, char type, const std::string& name) {
    std::stringstream ss(content); std::string line;
    while (std::getline(ss, line)) {
        if (line.empty() || line[0] == '0') continue;
        auto t = splitCSV(line);
        if (type == 'G' && t.size() >= 3 && t[1] == "G" && t[2] == name) return true;
        if (type == 'U' && t.size() >= 4 && t[1] == "U" && t[3] == name) return true;
    }
    return false;
}

static int nextId(const std::string& content, char type) {
    int maxId = 0;
    std::stringstream ss(content); std::string line;
    while (std::getline(ss, line)) {
        if (line.empty() || line[0] == '0') continue;
        auto t = splitCSV(line);
        if (!t.empty() && t.size() > 1 && t[1].size() == 1 && t[1][0] == type) {
            try { int id = std::stoi(t[0]); if (id > maxId) maxId = id; } catch(...) {}
        }
    }
    return maxId + 1;
}

// ─── login ───────────────────────────────────────────────────────────────────
void UserManager::login(const std::map<std::string,std::string>& p) {
    if (session.active) {
        std::cout << "Error [login]: Sesion activa (" << session.user << "). Haz logout primero.\n";
        return;
    }
    if (!p.count("user") || !p.count("pass") || !p.count("id")) {
        std::cout << "Error [login]: -user, -pass, -id obligatorios.\n"; return;
    }
    std::string user = p.at("user"), pwd = p.at("pass"), id = p.at("id");

    std::string diskPath; int partStart, partSize;
    if (!DiskManager::getPartitionInfo(id, diskPath, partStart, partSize)) {
        std::cout << "Error [login]: Particion " << id << " no montada.\n"; return;
    }

    std::string content = readUsersFile(diskPath, partStart);
    std::stringstream ss(content); std::string line;
    bool ok = false;
    while (std::getline(ss, line)) {
        if (line.empty() || line[0] == '0') continue;
        auto t = splitCSV(line);
        if (t.size() >= 5 && t[1] == "U" && t[3] == user && t[4] == pwd) {
            session.active       = true;
            session.uid          = std::stoi(t[0]);
            session.user         = user;
            session.group        = t[2];
            session.partition_id = id;
            // Find group id
            std::stringstream ss2(content); std::string gl;
            while (std::getline(ss2, gl)) {
                if (gl.empty() || gl[0] == '0') continue;
                auto gt = splitCSV(gl);
                if (gt.size() >= 3 && gt[1] == "G" && gt[2] == t[2]) {
                    session.gid = std::stoi(gt[0]); break;
                }
            }
            ok = true; break;
        }
    }
    if (ok) std::cout << "Exito [login]: Sesion iniciada para '" << user << "'.\n";
    else    std::cout << "Error [login]: Credenciales incorrectas.\n";
}

// ─── logout ──────────────────────────────────────────────────────────────────
void UserManager::logout() {
    if (!session.active) { std::cout << "Error [logout]: No hay sesion activa.\n"; return; }
    std::cout << "Exito [logout]: Sesion de '" << session.user << "' cerrada.\n";
    session = ActiveSession();
}

// ─── mkgrp ───────────────────────────────────────────────────────────────────
void UserManager::mkgrp(const std::map<std::string,std::string>& p) {
    if (!session.active || session.user != "root") {
        std::cout << "Error [mkgrp]: Solo root puede ejecutar este comando.\n"; return;
    }
    if (!p.count("name")) { std::cout << "Error [mkgrp]: -name obligatorio.\n"; return; }
    std::string name = p.at("name");
    if (name.size() > 10) { std::cout << "Error [mkgrp]: Nombre > 10 chars.\n"; return; }

    std::string diskPath; int ps, pz;
    DiskManager::getPartitionInfo(session.partition_id, diskPath, ps, pz);
    std::string content = readUsersFile(diskPath, ps);

    if (userExists(content, 'G', name)) {
        std::cout << "Error [mkgrp]: Grupo '" << name << "' ya existe.\n"; return;
    }
    content += std::to_string(nextId(content, 'G')) + ",G," + name + "\n";
    if (session.partition_id.size() >= 1) {
        // Registrar en journal ANTES de modificar el archivo users.txt
        FileSystem::writeJournalEntry(diskPath, ps, "mkgrp", "/users.txt", name.c_str());
    }
    writeUsersFile(diskPath, ps, content);
    std::cout << "Exito [mkgrp]: Grupo '" << name << "' creado.\n";
}

// ─── rmgrp ───────────────────────────────────────────────────────────────────
void UserManager::rmgrp(const std::map<std::string,std::string>& p) {
    if (!session.active || session.user != "root") {
        std::cout << "Error [rmgrp]: Solo root.\n"; return;
    }
    if (!p.count("name")) { std::cout << "Error [rmgrp]: -name obligatorio.\n"; return; }
    std::string name = p.at("name");

    std::string diskPath; int ps, pz;
    DiskManager::getPartitionInfo(session.partition_id, diskPath, ps, pz);
    std::string content = readUsersFile(diskPath, ps);

    std::string newContent; bool found = false;
    std::stringstream ss(content); std::string line;
    while (std::getline(ss, line)) {
        if (line.empty()) continue;
        auto t = splitCSV(line);
        if (!found && t.size() >= 3 && t[0] != "0" && t[1] == "G" && t[2] == name) {
            newContent += "0,G," + name + "\n"; found = true;
        } else newContent += line + "\n";
    }
    if (!found) { std::cout << "Error [rmgrp]: Grupo '" << name << "' no existe.\n"; return; }
    // Registrar en journal ANTES de modificar el archivo users.txt
    FileSystem::writeJournalEntry(diskPath, ps, "rmgrp", "/users.txt", name.c_str());
    writeUsersFile(diskPath, ps, newContent);
    std::cout << "Exito [rmgrp]: Grupo '" << name << "' eliminado.\n";
}

// ─── mkusr ───────────────────────────────────────────────────────────────────
void UserManager::mkusr(const std::map<std::string,std::string>& p) {
    if (!session.active || session.user != "root") {
        std::cout << "Error [mkusr]: Solo root.\n"; return;
    }
    if (!p.count("user") || !p.count("pass") || !p.count("grp")) {
        std::cout << "Error [mkusr]: -user, -pass, -grp obligatorios.\n"; return;
    }
    std::string user = p.at("user"), pwd = p.at("pass"), grp = p.at("grp");
    if (user.size()>10||pwd.size()>10||grp.size()>10) {
        std::cout << "Error [mkusr]: Campos max 10 chars.\n"; return;
    }

    std::string diskPath; int ps, pz;
    DiskManager::getPartitionInfo(session.partition_id, diskPath, ps, pz);
    std::string content = readUsersFile(diskPath, ps);

    if (!userExists(content, 'G', grp)) {
        std::cout << "Error [mkusr]: Grupo '" << grp << "' no existe.\n"; return;
    }
    if (userExists(content, 'U', user)) {
        std::cout << "Error [mkusr]: Usuario '" << user << "' ya existe.\n"; return;
    }
    content += std::to_string(nextId(content, 'U')) + ",U," + grp + "," + user + "," + pwd + "\n";
    // Registrar en journal ANTES de modificar el archivo users.txt
    FileSystem::writeJournalEntry(diskPath, ps, "mkusr", "/users.txt", user.c_str());
    writeUsersFile(diskPath, ps, content);
    std::cout << "Exito [mkusr]: Usuario '" << user << "' creado.\n";
}

// ─── rmusr ───────────────────────────────────────────────────────────────────
void UserManager::rmusr(const std::map<std::string,std::string>& p) {
    if (!session.active || session.user != "root") {
        std::cout << "Error [rmusr]: Solo root.\n"; return;
    }
    if (!p.count("user")) { std::cout << "Error [rmusr]: -user obligatorio.\n"; return; }
    std::string user = p.at("user");

    std::string diskPath; int ps, pz;
    DiskManager::getPartitionInfo(session.partition_id, diskPath, ps, pz);
    std::string content = readUsersFile(diskPath, ps);

    std::string newContent; bool found = false;
    std::stringstream ss(content); std::string line;
    while (std::getline(ss, line)) {
        if (line.empty()) continue;
        auto t = splitCSV(line);
        if (!found && t.size() >= 4 && t[0] != "0" && t[1] == "U" && t[3] == user) {
            newContent += "0,U," + t[2] + "," + t[3] + "," + (t.size()>4?t[4]:"") + "\n";
            found = true;
        } else newContent += line + "\n";
    }
    if (!found) { std::cout << "Error [rmusr]: Usuario '" << user << "' no existe.\n"; return; }
    // Registrar en journal ANTES de modificar el archivo users.txt
    FileSystem::writeJournalEntry(diskPath, ps, "rmusr", "/users.txt", user.c_str());
    writeUsersFile(diskPath, ps, newContent);
    std::cout << "Exito [rmusr]: Usuario '" << user << "' eliminado.\n";
}

// ─── chgrp ───────────────────────────────────────────────────────────────────
void UserManager::chgrp(const std::map<std::string,std::string>& p) {
    if (!session.active || session.user != "root") {
        std::cout << "Error [chgrp]: Solo root.\n"; return;
    }
    if (!p.count("user") || !p.count("grp")) {
        std::cout << "Error [chgrp]: -user y -grp obligatorios.\n"; return;
    }
    std::string user = p.at("user"), grp = p.at("grp");

    std::string diskPath; int ps, pz;
    DiskManager::getPartitionInfo(session.partition_id, diskPath, ps, pz);
    std::string content = readUsersFile(diskPath, ps);

    if (!userExists(content, 'G', grp)) {
        std::cout << "Error [chgrp]: Grupo '" << grp << "' no existe.\n"; return;
    }

    std::string newContent; bool found = false;
    std::stringstream ss(content); std::string line;
    while (std::getline(ss, line)) {
        if (line.empty()) continue;
        auto t = splitCSV(line);
        if (!found && t.size() >= 4 && t[0] != "0" && t[1] == "U" && t[3] == user) {
            newContent += t[0] + ",U," + grp + "," + t[3] + "," + (t.size()>4?t[4]:"") + "\n";
            found = true;
        } else newContent += line + "\n";
    }
    if (!found) { std::cout << "Error [chgrp]: Usuario '" << user << "' no encontrado.\n"; return; }
    // Registrar en journal ANTES de modificar el archivo users.txt
    FileSystem::writeJournalEntry(diskPath, ps, "chgrp", "/users.txt", (user+"->"+grp).c_str());
    writeUsersFile(diskPath, ps, newContent);
    std::cout << "Exito [chgrp]: Usuario '" << user << "' cambiado al grupo '" << grp << "'.\n";
}
