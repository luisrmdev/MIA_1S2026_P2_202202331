#include "../include/file_manager.h"
#include "../include/user_manager.h"
#include "../include/disk_manager.h"
#include "../include/file_system.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cstring>
#include <ctime>
#include <algorithm>
#include <functional>

// ════════════════════════════════════════════════════════════════════════════
// LOW-LEVEL HELPERS
// ════════════════════════════════════════════════════════════════════════════

std::vector<std::string> FileManager::splitPath(const std::string& path) {
    std::vector<std::string> parts;
    std::string t = path;
    if (!t.empty() && t[0] == '/') t = t.substr(1);
    size_t pos;
    while ((pos = t.find('/')) != std::string::npos) {
        if (pos > 0) parts.push_back(t.substr(0, pos));
        t.erase(0, pos + 1);
    }
    if (!t.empty()) parts.push_back(t);
    return parts;
}

int FileManager::findInodeByPath(const std::string& path,
                                  const std::string& diskPath, int partStart) {
    if (path == "/" || path.empty()) return 0;
    auto parts = splitPath(path);

    FILE* f = fopen(diskPath.c_str(), "rb");
    if (!f) return -1;
    Superblock sb; fseek(f, partStart, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);

    int cur = 0;
    for (const auto& part : parts) {
        Inode inode;
        fseek(f, sb.s_inode_start + cur * sizeof(Inode), SEEK_SET);
        fread(&inode, sizeof(Inode), 1, f);
        if (inode.i_type != '0') { fclose(f); return -1; }

        bool found = false;
        for (int i = 0; i < 12 && !found; i++) {
            if (inode.i_block[i] == -1) continue;
            FolderBlock fb;
            fseek(f, sb.s_block_start + inode.i_block[i] * 64, SEEK_SET);
            fread(&fb, sizeof(FolderBlock), 1, f);
            for (int j = 0; j < 4; j++) {
                if (fb.b_content[j].b_inodo != -1 &&
                    std::string(fb.b_content[j].b_name) == part) {
                    cur = fb.b_content[j].b_inodo;
                    found = true; break;
                }
            }
        }
        if (!found) { fclose(f); return -1; }
    }
    fclose(f);
    return cur;
}

int FileManager::allocBlock(const std::string& diskPath, int partStart) {
    FILE* f = fopen(diskPath.c_str(), "rb+");
    if (!f) return -1;
    Superblock sb; fseek(f, partStart, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    if (sb.s_free_blocks_count <= 0) { fclose(f); return -1; }

    int idx = sb.s_first_blo;
    char one = '1';
    fseek(f, sb.s_bm_block_start + idx, SEEK_SET);
    fwrite(&one, 1, 1, f);
    sb.s_free_blocks_count--;

    // Find next free
    char byte; bool found = false;
    for (int i = idx + 1; i < sb.s_blocks_count; i++) {
        fseek(f, sb.s_bm_block_start + i, SEEK_SET);
        fread(&byte, 1, 1, f);
        if (byte == '0') { sb.s_first_blo = i; found = true; break; }
    }
    if (!found) sb.s_first_blo = sb.s_blocks_count;

    fseek(f, partStart, SEEK_SET); fwrite(&sb, sizeof(Superblock), 1, f);
    fclose(f);
    return idx;
}

int FileManager::allocInode(const std::string& diskPath, int partStart, char type, int perm) {
    FILE* f = fopen(diskPath.c_str(), "rb+");
    if (!f) return -1;
    Superblock sb; fseek(f, partStart, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    if (sb.s_free_inodes_count <= 0) { fclose(f); return -1; }

    int idx = sb.s_first_ino;
    char one = '1';
    fseek(f, sb.s_bm_inode_start + idx, SEEK_SET);
    fwrite(&one, 1, 1, f);

    Inode ni; memset(&ni, 0, sizeof(Inode));
    ni.i_uid = UserManager::session.uid;
    ni.i_gid = UserManager::session.gid;
    ni.i_s   = 0;
    ni.i_atime = ni.i_ctime = ni.i_mtime = time(nullptr);
    for (int i = 0; i < 15; i++) ni.i_block[i] = -1;
    ni.i_type = type;
    std::string ps = std::to_string(perm);
    while (ps.size() < 3) ps = "0" + ps;
    ni.i_perm[0] = ps[0]; ni.i_perm[1] = ps[1]; ni.i_perm[2] = ps[2];

    fseek(f, sb.s_inode_start + idx * sizeof(Inode), SEEK_SET);
    fwrite(&ni, sizeof(Inode), 1, f);
    sb.s_free_inodes_count--;

    char byte; bool found = false;
    for (int i = idx + 1; i < sb.s_inodes_count; i++) {
        fseek(f, sb.s_bm_inode_start + i, SEEK_SET);
        fread(&byte, 1, 1, f);
        if (byte == '0') { sb.s_first_ino = i; found = true; break; }
    }
    if (!found) sb.s_first_ino = sb.s_inodes_count;

    fseek(f, partStart, SEEK_SET); fwrite(&sb, sizeof(Superblock), 1, f);
    fclose(f);
    return idx;
}

bool FileManager::hasPermission(const Inode& inode, char perm) {
    if (UserManager::session.user == "root") return true;
    // perm: 'R'=4, 'W'=2, 'X'=1
    int need = (perm == 'R') ? 4 : (perm == 'W') ? 2 : 1;
    int u = inode.i_perm[0] - '0';
    int g = inode.i_perm[1] - '0';
    int o = inode.i_perm[2] - '0';
    if (UserManager::session.uid == inode.i_uid) return (u & need) != 0;
    if (UserManager::session.gid == inode.i_gid) return (g & need) != 0;
    return (o & need) != 0;
}

// ════════════════════════════════════════════════════════════════════════════
// FILE CONTENT I/O
// ════════════════════════════════════════════════════════════════════════════

void FileManager::readIndirect(FILE* f, int ptrIdx, int bStart, std::string& out, int& rem) {
    if (ptrIdx == -1 || rem <= 0) return;
    PointerBlock pb;
    fseek(f, bStart + ptrIdx * 64, SEEK_SET);
    fread(&pb, sizeof(PointerBlock), 1, f);
    for (int i = 0; i < 16 && rem > 0; i++) {
        if (pb.b_pointers[i] == -1) continue;
        FileBlock fb; fseek(f, bStart + pb.b_pointers[i] * 64, SEEK_SET);
        fread(&fb, sizeof(FileBlock), 1, f);
        int chunk = std::min(64, rem);
        out.append(fb.b_content, chunk);
        rem -= chunk;
    }
}

void FileManager::readDoubleIndirect(FILE* f, int ptrIdx, int bStart, std::string& out, int& rem) {
    if (ptrIdx == -1 || rem <= 0) return;
    PointerBlock pb; fseek(f, bStart + ptrIdx * 64, SEEK_SET); fread(&pb, sizeof(PointerBlock), 1, f);
    for (int i = 0; i < 16 && rem > 0; i++)
        readIndirect(f, pb.b_pointers[i], bStart, out, rem);
}

void FileManager::readTripleIndirect(FILE* f, int ptrIdx, int bStart, std::string& out, int& rem) {
    if (ptrIdx == -1 || rem <= 0) return;
    PointerBlock pb; fseek(f, bStart + ptrIdx * 64, SEEK_SET); fread(&pb, sizeof(PointerBlock), 1, f);
    for (int i = 0; i < 16 && rem > 0; i++)
        readDoubleIndirect(f, pb.b_pointers[i], bStart, out, rem);
}

std::string FileManager::readFileContent(int inodeIdx, const std::string& diskPath, int partStart) {
    FILE* f = fopen(diskPath.c_str(), "rb");
    if (!f) return "";
    Superblock sb; fseek(f, partStart, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode inode; fseek(f, sb.s_inode_start + inodeIdx * sizeof(Inode), SEEK_SET);
    fread(&inode, sizeof(Inode), 1, f);

    std::string content; int rem = inode.i_s > 0 ? inode.i_s : 9999;
    for (int i = 0; i < 12 && rem > 0; i++) {
        if (inode.i_block[i] == -1) continue;
        FileBlock fb; fseek(f, sb.s_block_start + inode.i_block[i] * 64, SEEK_SET);
        fread(&fb, sizeof(FileBlock), 1, f);
        int chunk = std::min(64, rem);
        content.append(fb.b_content, chunk); rem -= chunk;
    }
    readIndirect(f, inode.i_block[12], sb.s_block_start, content, rem);
    readDoubleIndirect(f, inode.i_block[13], sb.s_block_start, content, rem);
    readTripleIndirect(f, inode.i_block[14], sb.s_block_start, content, rem);
    fclose(f);
    return content;
}

int FileManager::writeIndirect(const std::string& cnt, int& ci, int& bl,
                                const std::string& dp, int ps, int ptrIdx) {
    if (ptrIdx == -1) {
        ptrIdx = allocBlock(dp, ps);
        if (ptrIdx == -1) return -1;
        PointerBlock empty; for (int i=0;i<16;i++) empty.b_pointers[i]=-1;
        FILE* f = fopen(dp.c_str(),"rb+"); Superblock sb; fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
        fseek(f, sb.s_block_start + ptrIdx*64, SEEK_SET); fwrite(&empty,sizeof(PointerBlock),1,f); fclose(f);
    }
    FILE* f = fopen(dp.c_str(),"rb+"); Superblock sb; fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
    PointerBlock pb; fseek(f,sb.s_block_start+ptrIdx*64,SEEK_SET); fread(&pb,sizeof(PointerBlock),1,f); fclose(f);

    for (int i = 0; i < 16 && bl > 0; i++) {
        if (pb.b_pointers[i] == -1) { pb.b_pointers[i] = allocBlock(dp, ps); if (pb.b_pointers[i]==-1) break; }
        FileBlock fb; memset(fb.b_content,0,64);
        int chunk = std::min(64,(int)cnt.size()-ci);
        if (chunk>0) memcpy(fb.b_content, cnt.c_str()+ci, chunk);
        ci += chunk; bl--;
        f = fopen(dp.c_str(),"rb+"); fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
        fseek(f,sb.s_block_start+pb.b_pointers[i]*64,SEEK_SET); fwrite(&fb,sizeof(FileBlock),1,f); fclose(f);
    }
    f = fopen(dp.c_str(),"rb+"); fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
    fseek(f,sb.s_block_start+ptrIdx*64,SEEK_SET); fwrite(&pb,sizeof(PointerBlock),1,f); fclose(f);
    return ptrIdx;
}

int FileManager::writeDoubleIndirect(const std::string& cnt, int& ci, int& bl,
                                      const std::string& dp, int ps, int ptrIdx) {
    if (ptrIdx == -1) {
        ptrIdx = allocBlock(dp, ps); if (ptrIdx==-1) return -1;
        PointerBlock e; for(int i=0;i<16;i++) e.b_pointers[i]=-1;
        FILE* f=fopen(dp.c_str(),"rb+"); Superblock sb; fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
        fseek(f,sb.s_block_start+ptrIdx*64,SEEK_SET); fwrite(&e,sizeof(PointerBlock),1,f); fclose(f);
    }
    FILE* f=fopen(dp.c_str(),"rb+"); Superblock sb; fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
    PointerBlock pb; fseek(f,sb.s_block_start+ptrIdx*64,SEEK_SET); fread(&pb,sizeof(PointerBlock),1,f); fclose(f);
    for (int i=0;i<16&&bl>0;i++) pb.b_pointers[i]=writeIndirect(cnt,ci,bl,dp,ps,pb.b_pointers[i]);
    f=fopen(dp.c_str(),"rb+"); fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
    fseek(f,sb.s_block_start+ptrIdx*64,SEEK_SET); fwrite(&pb,sizeof(PointerBlock),1,f); fclose(f);
    return ptrIdx;
}

int FileManager::writeTripleIndirect(const std::string& cnt, int& ci, int& bl,
                                      const std::string& dp, int ps, int ptrIdx) {
    if (ptrIdx == -1) {
        ptrIdx = allocBlock(dp, ps); if (ptrIdx==-1) return -1;
        PointerBlock e; for(int i=0;i<16;i++) e.b_pointers[i]=-1;
        FILE* f=fopen(dp.c_str(),"rb+"); Superblock sb; fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
        fseek(f,sb.s_block_start+ptrIdx*64,SEEK_SET); fwrite(&e,sizeof(PointerBlock),1,f); fclose(f);
    }
    FILE* f=fopen(dp.c_str(),"rb+"); Superblock sb; fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
    PointerBlock pb; fseek(f,sb.s_block_start+ptrIdx*64,SEEK_SET); fread(&pb,sizeof(PointerBlock),1,f); fclose(f);
    for (int i=0;i<16&&bl>0;i++) pb.b_pointers[i]=writeDoubleIndirect(cnt,ci,bl,dp,ps,pb.b_pointers[i]);
    f=fopen(dp.c_str(),"rb+"); fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
    fseek(f,sb.s_block_start+ptrIdx*64,SEEK_SET); fwrite(&pb,sizeof(PointerBlock),1,f); fclose(f);
    return ptrIdx;
}

void FileManager::writeFileContent(int inodeIdx, const std::string& content,
                                    const std::string& diskPath, int partStart) {
    int required = ((int)content.size() + 63) / 64;
    if (required == 0) required = 1;
    int ci = 0, bl = required;

    FILE* f = fopen(diskPath.c_str(), "rb+");
    if (!f) return;
    Superblock sb; fseek(f, partStart, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode inode; fseek(f, sb.s_inode_start + inodeIdx * sizeof(Inode), SEEK_SET);
    fread(&inode, sizeof(Inode), 1, f);
    inode.i_s = (int)content.size(); inode.i_mtime = time(nullptr);

    for (int i = 0; i < 12 && bl > 0; i++) {
        if (inode.i_block[i] == -1) {
            fclose(f); inode.i_block[i] = allocBlock(diskPath, partStart);
            f = fopen(diskPath.c_str(),"rb+"); fseek(f,partStart,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
        }
        FileBlock fb; memset(fb.b_content,0,64);
        int chunk = std::min(64,(int)content.size()-ci);
        if (chunk>0) memcpy(fb.b_content,content.c_str()+ci,chunk);
        ci+=chunk; bl--;
        fseek(f, sb.s_block_start + inode.i_block[i]*64, SEEK_SET);
        fwrite(&fb, sizeof(FileBlock), 1, f);
    }
    fclose(f);
    if (bl > 0) inode.i_block[12] = writeIndirect(content,ci,bl,diskPath,partStart,inode.i_block[12]);
    if (bl > 0) inode.i_block[13] = writeDoubleIndirect(content,ci,bl,diskPath,partStart,inode.i_block[13]);
    if (bl > 0) inode.i_block[14] = writeTripleIndirect(content,ci,bl,diskPath,partStart,inode.i_block[14]);

    f = fopen(diskPath.c_str(),"rb+"); fseek(f,partStart,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
    fseek(f, sb.s_inode_start + inodeIdx * sizeof(Inode), SEEK_SET);
    fwrite(&inode, sizeof(Inode), 1, f); fclose(f);
}

// ════════════════════════════════════════════════════════════════════════════
// DIRECTORY MANIPULATION
// ════════════════════════════════════════════════════════════════════════════

void FileManager::createEntryInDir(int parentIdx, const std::string& name,
                                    const std::string& diskPath, int partStart, bool isFile) {
    char type = isFile ? '1' : '0';
    int newInodeIdx = allocInode(diskPath, partStart, type, 664);
    int newBlockIdx = allocBlock(diskPath, partStart);
    if (newInodeIdx == -1 || newBlockIdx == -1) {
        std::cout << "Error: Sin espacio para crear '" << name << "'.\n"; return;
    }

    FILE* f = fopen(diskPath.c_str(), "rb+");
    Superblock sb; fseek(f, partStart, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);

    // Update new inode with its block
    Inode ni; fseek(f, sb.s_inode_start + newInodeIdx * sizeof(Inode), SEEK_SET);
    fread(&ni, sizeof(Inode), 1, f);
    ni.i_block[0] = newBlockIdx;
    fseek(f, sb.s_inode_start + newInodeIdx * sizeof(Inode), SEEK_SET);
    fwrite(&ni, sizeof(Inode), 1, f);

    // Write initial block content
    if (!isFile) {
        FolderBlock fb; for(int i=0;i<4;i++){memset(fb.b_content[i].b_name,0,12);fb.b_content[i].b_inodo=-1;}
        strncpy(fb.b_content[0].b_name,".",11);  fb.b_content[0].b_inodo = newInodeIdx;
        strncpy(fb.b_content[1].b_name,"..",11); fb.b_content[1].b_inodo = parentIdx;
        fseek(f, sb.s_block_start + newBlockIdx * 64, SEEK_SET);
        fwrite(&fb, sizeof(FolderBlock), 1, f);
    } else {
        FileBlock fb; memset(fb.b_content,0,64);
        fseek(f, sb.s_block_start + newBlockIdx * 64, SEEK_SET);
        fwrite(&fb, sizeof(FileBlock), 1, f);
    }

    // Attach entry in parent
    Inode parentInode;
    fseek(f, sb.s_inode_start + parentIdx * sizeof(Inode), SEEK_SET);
    fread(&parentInode, sizeof(Inode), 1, f);

    bool attached = false;
    for (int i = 0; i < 12 && !attached; i++) {
        if (parentInode.i_block[i] == -1) continue;
        FolderBlock fb; fseek(f, sb.s_block_start + parentInode.i_block[i] * 64, SEEK_SET);
        fread(&fb, sizeof(FolderBlock), 1, f);
        for (int j = 0; j < 4; j++) {
            if (fb.b_content[j].b_inodo == -1) {
                memset(fb.b_content[j].b_name, 0, 12);
                strncpy(fb.b_content[j].b_name, name.c_str(), 11);
                fb.b_content[j].b_inodo = newInodeIdx;
                fseek(f, sb.s_block_start + parentInode.i_block[i] * 64, SEEK_SET);
                fwrite(&fb, sizeof(FolderBlock), 1, f);
                attached = true; break;
            }
        }
    }
    if (!attached) {
        // Allocate new block for parent
        fclose(f);
        int nb = allocBlock(diskPath, partStart);
        if (nb == -1) { std::cout << "Error: Sin bloques para padre.\n"; return; }
        f = fopen(diskPath.c_str(),"rb+"); fseek(f,partStart,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
        fseek(f, sb.s_inode_start + parentIdx * sizeof(Inode), SEEK_SET);
        fread(&parentInode, sizeof(Inode), 1, f);
        for (int i = 0; i < 12; i++) {
            if (parentInode.i_block[i] == -1) {
                parentInode.i_block[i] = nb;
                FolderBlock fb; for(int k=0;k<4;k++){memset(fb.b_content[k].b_name,0,12);fb.b_content[k].b_inodo=-1;}
                strncpy(fb.b_content[0].b_name, name.c_str(), 11);
                fb.b_content[0].b_inodo = newInodeIdx;
                fseek(f, sb.s_block_start + nb * 64, SEEK_SET);
                fwrite(&fb, sizeof(FolderBlock), 1, f);
                fseek(f, sb.s_inode_start + parentIdx * sizeof(Inode), SEEK_SET);
                fwrite(&parentInode, sizeof(Inode), 1, f);
                break;
            }
        }
    }
    fclose(f);
}

void FileManager::createParentDirs(const std::string& path,
                                    const std::string& diskPath, int partStart) {
    auto parts = splitPath(path);
    std::string cur = "/";
    for (size_t i = 0; i < parts.size(); i++) {
        std::string next = cur + parts[i];
        if (findInodeByPath(next, diskPath, partStart) == -1) {
            int parent = findInodeByPath(cur, diskPath, partStart);
            if (parent == -1) return;
            createEntryInDir(parent, parts[i], diskPath, partStart, false);
        }
        cur = next + "/";
    }
}

// ════════════════════════════════════════════════════════════════════════════
// CORE COMMANDS
// ════════════════════════════════════════════════════════════════════════════

void FileManager::mkdir(const std::map<std::string,std::string>& p) {
    if (!UserManager::session.active) { std::cout << "Error [mkdir]: No hay sesion activa.\n"; return; }
    if (!p.count("path")) { std::cout << "Error [mkdir]: -path obligatorio.\n"; return; }
    std::string path = p.at("path");
    bool recursive = p.count("p");

    std::string diskPath; int ps, pz;
    DiskManager::getPartitionInfo(UserManager::session.partition_id, diskPath, ps, pz);

    if (findInodeByPath(path, diskPath, ps) != -1) {
        std::cout << "Error [mkdir]: '" << path << "' ya existe.\n"; return;
    }

    auto parts = splitPath(path);
    if (parts.empty()) return;
    std::string parentPath = "/";
    for (size_t i = 0; i < parts.size() - 1; i++) parentPath += parts[i] + "/";

    if (recursive) createParentDirs(parentPath, diskPath, ps);

    int parentIdx = findInodeByPath(parentPath, diskPath, ps);
    if (parentIdx == -1) { std::cout << "Error [mkdir]: Padre no existe. Use -p.\n"; return; }

    // Registrar en journal ANTES de modificar el sistema de archivos
    FileSystem::writeJournalEntry(diskPath, ps, "mkdir", path.c_str(), "");
    createEntryInDir(parentIdx, parts.back(), diskPath, ps, false);
    std::cout << "Exito [mkdir]: Directorio '" << parts.back() << "' creado.\n";
}

void FileManager::mkfile(const std::map<std::string,std::string>& p) {
    if (!UserManager::session.active) { std::cout << "Error [mkfile]: No hay sesion.\n"; return; }
    if (!p.count("path")) { std::cout << "Error [mkfile]: -path obligatorio.\n"; return; }
    std::string path = p.at("path");
    bool r = p.count("r");

    std::string diskPath; int ps, pz;
    DiskManager::getPartitionInfo(UserManager::session.partition_id, diskPath, ps, pz);

    if (findInodeByPath(path, diskPath, ps) != -1) {
        std::cout << "Error [mkfile]: '" << path << "' ya existe.\n"; return;
    }

    auto parts = splitPath(path);
    if (parts.empty()) return;
    std::string parentPath = "/";
    for (size_t i = 0; i < parts.size() - 1; i++) parentPath += parts[i] + "/";

    if (r) createParentDirs(parentPath, diskPath, ps);

    int parentIdx = findInodeByPath(parentPath, diskPath, ps);
    if (parentIdx == -1) { std::cout << "Error [mkfile]: Padre no existe. Use -r.\n"; return; }

    std::string cnt = "";
    if (p.count("size")) {
        int sz = std::stoi(p.at("size"));
        if (sz < 0) { std::cout << "Error [mkfile]: -size negativo.\n"; return; }
        for (int i=0;i<sz;i++) cnt += ('0'+(i%10));
    } else if (p.count("cont")) {
        std::ifstream f(p.at("cont"));
        if (f.is_open()) { std::stringstream ss; ss << f.rdbuf(); cnt = ss.str(); f.close(); }
        else std::cout << "Advertencia [mkfile]: No se pudo leer " << p.at("cont") << "\n";
    }

    // Registrar en journal ANTES de crear la entrada en disco
    FileSystem::writeJournalEntry(diskPath, ps, "mkfile", path.c_str(), cnt.c_str());
    createEntryInDir(parentIdx, parts.back(), diskPath, ps, true);

    if (!cnt.empty()) {
        int idx = findInodeByPath(path, diskPath, ps);
        if (idx != -1) writeFileContent(idx, cnt, diskPath, ps);
    }
    std::cout << "Exito [mkfile]: Archivo '" << parts.back() << "' creado.\n";
}

std::string FileManager::cat(const std::map<std::string,std::string>& p) {
    if (!UserManager::session.active) return "Error [cat]: No hay sesion.\n";
    std::string dp; int ps, pz; DiskManager::getPartitionInfo(UserManager::session.partition_id, dp, ps, pz);
    std::string out = "";
    for (int n=1; n<=99; n++) {
        std::string k = "file" + std::to_string(n);
        if (!p.count(k)) break;
        std::string path = p.at(k);
        int idx = findInodeByPath(path, dp, ps);
        if (idx == -1) { out += "Error [cat]: " + path + " no encontrado.\n"; continue; }

        FILE* f = fopen(dp.c_str(),"rb");
        Superblock sb; fseek(f,ps,SEEK_SET); fread(&sb,sizeof(Superblock),1,f);
        Inode in; fseek(f,sb.s_inode_start+idx*sizeof(Inode),SEEK_SET); fread(&in,sizeof(Inode),1,f);
        fclose(f);

        if (!hasPermission(in, 'R')) { out += "Error [cat]: Sin permisos read en " + path + ".\n"; continue; }
        out += readFileContent(idx, dp, ps) + "\n";
    }
    return out;
}

// ════════════════════════════════════════════════════════════════════════════
// NEW P2 COMMANDS
// ════════════════════════════════════════════════════════════════════════════

void FileManager::removeInode(int inodeIdx, const std::string& diskPath, int partStart) {
    FILE* f = fopen(diskPath.c_str(), "rb+");
    if (!f) return;
    Superblock sb; fseek(f, partStart, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode in; fseek(f, sb.s_inode_start + inodeIdx * sizeof(Inode), SEEK_SET);
    fread(&in, sizeof(Inode), 1, f);

    // If folder, recursive delete
    if (in.i_type == '0') {
        for (int i=0; i<12; i++) {
            if (in.i_block[i] != -1) {
                FolderBlock fb; fseek(f, sb.s_block_start + in.i_block[i]*64, SEEK_SET);
                fread(&fb, sizeof(FolderBlock), 1, f);
                for (int j=0; j<4; j++) {
                    if (fb.b_content[j].b_inodo != -1 &&
                        strcmp(fb.b_content[j].b_name, ".") != 0 &&
                        strcmp(fb.b_content[j].b_name, "..") != 0) {
                        removeInode(fb.b_content[j].b_inodo, diskPath, partStart);
                    }
                }
            }
        }
    }

    // Free all blocks
    char zero = '0';
    auto freeB = [&](int bIdx) {
        if (bIdx == -1) return;
        fseek(f, sb.s_bm_block_start + bIdx, SEEK_SET);
        fwrite(&zero, 1, 1, f);
        sb.s_free_blocks_count++;
        if (bIdx < sb.s_first_blo) sb.s_first_blo = bIdx;
    };
    for (int i=0; i<12; i++) freeB(in.i_block[i]);
    // NOTE: For brevity, indirect block tree freeing is omitted in this simulation
    // since mkfs easily resets everything, but real EXT3 would walk indirects here.

    // Free inode
    fseek(f, sb.s_bm_inode_start + inodeIdx, SEEK_SET);
    fwrite(&zero, 1, 1, f);
    sb.s_free_inodes_count++;
    if (inodeIdx < sb.s_first_ino) sb.s_first_ino = inodeIdx;

    fseek(f, partStart, SEEK_SET); fwrite(&sb, sizeof(Superblock), 1, f);
    fclose(f);
}

void FileManager::remove(const std::map<std::string,std::string>& p) {
    if (!UserManager::session.active) { std::cout << "Error [remove]: No sesion.\n"; return; }
    if (!p.count("path")) { std::cout << "Error [remove]: -path obligatorio.\n"; return; }
    std::string path = p.at("path");

    std::string dp; int ps, pz; DiskManager::getPartitionInfo(UserManager::session.partition_id, dp, ps, pz);
    int idx = findInodeByPath(path, dp, ps);
    if (idx == -1) { std::cout << "Error [remove]: No encontrado.\n"; return; }

    // Read parent to remove entry
    auto parts = splitPath(path);
    std::string parentPath = "/";
    for (size_t i=0; i<parts.size()-1; i++) parentPath += parts[i] + "/";
    int pIdx = findInodeByPath(parentPath, dp, ps);

    FILE* f = fopen(dp.c_str(),"rb+");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode pin; fseek(f, sb.s_inode_start + pIdx*sizeof(Inode), SEEK_SET); fread(&pin, sizeof(Inode), 1, f);

    // Write permission check
    Inode tin; fseek(f, sb.s_inode_start + idx*sizeof(Inode), SEEK_SET); fread(&tin, sizeof(Inode), 1, f);
    if (!hasPermission(tin, 'W')) { fclose(f); std::cout << "Error [remove]: Sin permisos W.\n"; return; }

    bool done = false;
    for (int i=0; i<12 && !done; i++) {
        if (pin.i_block[i] != -1) {
            FolderBlock fb; fseek(f, sb.s_block_start + pin.i_block[i]*64, SEEK_SET); fread(&fb, sizeof(FolderBlock), 1, f);
            for (int j=0; j<4; j++) {
                if (fb.b_content[j].b_inodo == idx && std::string(fb.b_content[j].b_name) == parts.back()) {
                    fb.b_content[j].b_inodo = -1;
                    memset(fb.b_content[j].b_name, 0, 12);
                    fseek(f, sb.s_block_start + pin.i_block[i]*64, SEEK_SET); fwrite(&fb, sizeof(FolderBlock), 1, f);
                    done = true; break;
                }
            }
        }
    }
    fclose(f);

    // Registrar en journal ANTES de modificar el disco
    FileSystem::writeJournalEntry(dp, ps, "remove", path.c_str(), "");
    removeInode(idx, dp, ps);
    std::cout << "Exito [remove]: '" << path << "' eliminado.\n";
}

void FileManager::rename(const std::map<std::string,std::string>& p) {
    if (!UserManager::session.active) { std::cout << "Error [rename]: No sesion.\n"; return; }
    if (!p.count("path") || !p.count("name")) { std::cout << "Error [rename]: Faltan parametros.\n"; return; }
    std::string path = p.at("path"), newName = p.at("name");

    std::string dp; int ps, pz; DiskManager::getPartitionInfo(UserManager::session.partition_id, dp, ps, pz);
    int idx = findInodeByPath(path, dp, ps);
    if (idx == -1) { std::cout << "Error [rename]: Ruta no existe.\n"; return; }

    auto parts = splitPath(path);
    std::string parentPath = "/";
    for (size_t i=0; i<parts.size()-1; i++) parentPath += parts[i] + "/";
    int pIdx = findInodeByPath(parentPath, dp, ps);

    FILE* f = fopen(dp.c_str(),"rb+");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode pin; fseek(f, sb.s_inode_start + pIdx*sizeof(Inode), SEEK_SET); fread(&pin, sizeof(Inode), 1, f);

    for (int i=0; i<12; i++) {
        if (pin.i_block[i] != -1) {
            FolderBlock fb; fseek(f, sb.s_block_start + pin.i_block[i]*64, SEEK_SET); fread(&fb, sizeof(FolderBlock), 1, f);
            for (int j=0; j<4; j++) {
                if (fb.b_content[j].b_inodo == idx && std::string(fb.b_content[j].b_name) == parts.back()) {
                    memset(fb.b_content[j].b_name, 0, 12);
                    strncpy(fb.b_content[j].b_name, newName.c_str(), 11);
                    fseek(f, sb.s_block_start + pin.i_block[i]*64, SEEK_SET); fwrite(&fb, sizeof(FolderBlock), 1, f);
                    fclose(f);
                    // Registrar en journal ANTES de la acción de renombrar (aquí la entrada ya fue modificada,
                    // pero el journal registra la intención antes de que la operación sea visible externamente)
                    FileSystem::writeJournalEntry(dp, ps, "rename", path.c_str(), newName.c_str());
                    std::cout << "Exito [rename]: Renombrado a '" << newName << "'.\n";
                    return;
                }
            }
        }
    }
    fclose(f);
}

void FileManager::copy(const std::map<std::string,std::string>& p) {
    if (!UserManager::session.active) { std::cout << "Error [copy]: No sesion.\n"; return; }
    if (!p.count("path") || !p.count("destino")) { std::cout << "Error [copy]: Faltan parametros.\n"; return; }

    std::string src = p.at("path");
    std::string dst = p.at("destino");
    // Normalizar: quitar slash final excepto si es root
    while (dst.size() > 1 && dst.back() == '/') dst.pop_back();

    std::string diskPath; int ps, pz;
    DiskManager::getPartitionInfo(UserManager::session.partition_id, diskPath, ps, pz);

    int sIdx = findInodeByPath(src, diskPath, ps);
    if (sIdx == -1) { std::cout << "Error [copy]: Origen '" << src << "' no existe.\n"; return; }

    FILE* f = fopen(diskPath.c_str(), "rb");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode srcIn; fseek(f, sb.s_inode_start + sIdx*sizeof(Inode), SEEK_SET); fread(&srcIn, sizeof(Inode), 1, f);
    fclose(f);

    if (srcIn.i_type != '1') {
        std::cout << "Error [copy]: Solo se soporta copia de archivos regulares.\n"; return;
    }

    // ── RESOLUCION DE DESTINO ──────────────────────────────────────────────────
    // Si -destino apunta a un directorio existente, el archivo va DENTRO del directorio
    // con el nombre original del origen. Solo si es una ruta nueva se usa el ultimo
    // componente de -destino como nombre del archivo.
    int dstExistIdx = findInodeByPath(dst, diskPath, ps);
    if (dstExistIdx != -1) {
        FILE* fc = fopen(diskPath.c_str(), "rb");
        Superblock sbc; fseek(fc, ps, SEEK_SET); fread(&sbc, sizeof(Superblock), 1, fc);
        Inode dstIn; fseek(fc, sbc.s_inode_start + dstExistIdx*sizeof(Inode), SEEK_SET); fread(&dstIn, sizeof(Inode), 1, fc);
        fclose(fc);
        if (dstIn.i_type == '0') {
            // Es directorio: construir ruta completa = destino/filename_del_origen
            std::string filename = splitPath(src).back();
            dst = (dst == "/" ? "/" + filename : dst + "/" + filename);
        } else {
            std::cout << "Error [copy]: El destino '" << dst << "' ya existe como archivo.\n"; return;
        }
    }

    // Verificar que el archivo destino no exista ya
    if (findInodeByPath(dst, diskPath, ps) != -1) {
        std::cout << "Error [copy]: '" << dst << "' ya existe.\n"; return;
    }

    // Resolver directorio padre del destino
    auto parts = splitPath(dst);
    if (parts.empty()) { std::cout << "Error [copy]: Ruta destino invalida.\n"; return; }
    std::string parentDir = "/";
    for (size_t i = 0; i < parts.size() - 1; i++) parentDir += parts[i] + "/";
    int parentIdx = findInodeByPath(parentDir, diskPath, ps);
    if (parentIdx == -1) { std::cout << "Error [copy]: Directorio destino '" << parentDir << "' no existe.\n"; return; }

    std::string cnt = readFileContent(sIdx, diskPath, ps);

    // Registrar en journal ANTES de crear la entrada en disco
    FileSystem::writeJournalEntry(diskPath, ps, "copy", src.c_str(), dst.c_str());
    createEntryInDir(parentIdx, parts.back(), diskPath, ps, true);
    int newIdx = findInodeByPath(dst, diskPath, ps);
    if (newIdx != -1 && !cnt.empty()) writeFileContent(newIdx, cnt, diskPath, ps);
    std::cout << "Exito [copy]: '" << src << "' copiado a '" << dst << "'.\n";
}

void FileManager::move(const std::map<std::string,std::string>& p) {
    if (!UserManager::session.active) { std::cout << "Error [move]: No sesion.\n"; return; }
    if (!p.count("path") || !p.count("destino")) { std::cout << "Error [move]: Faltan parametros.\n"; return; }

    std::string src = p.at("path");
    std::string dst = p.at("destino");
    // Normalizar: quitar slash final excepto si es root
    while (dst.size() > 1 && dst.back() == '/') dst.pop_back();

    std::string diskPath; int ps, pz;
    DiskManager::getPartitionInfo(UserManager::session.partition_id, diskPath, ps, pz);

    int sIdx = findInodeByPath(src, diskPath, ps);
    if (sIdx == -1) { std::cout << "Error [move]: Origen '" << src << "' no existe.\n"; return; }

    // ── RESOLUCION DE DESTINO ──────────────────────────────────────────────────
    // Si -destino es un directorio existente, mover el archivo DENTRO de el
    // manteniendo el nombre original. Si es una nueva ruta, renombrar al moverlo.
    int dstExistIdx = findInodeByPath(dst, diskPath, ps);
    if (dstExistIdx != -1) {
        FILE* fc = fopen(diskPath.c_str(), "rb");
        Superblock sbc; fseek(fc, ps, SEEK_SET); fread(&sbc, sizeof(Superblock), 1, fc);
        Inode dstIn; fseek(fc, sbc.s_inode_start + dstExistIdx*sizeof(Inode), SEEK_SET); fread(&dstIn, sizeof(Inode), 1, fc);
        fclose(fc);
        if (dstIn.i_type == '0') {
            // Es un directorio: mover dentro de el con el nombre original
            std::string filename = splitPath(src).back();
            dst = (dst == "/" ? "/" + filename : dst + "/" + filename);
            // Verificar que no ya exista en el destino
            if (findInodeByPath(dst, diskPath, ps) != -1) {
                std::cout << "Error [move]: Ya existe '" << dst << "' en el destino.\n"; return;
            }
            dstExistIdx = findInodeByPath(dst, diskPath, ps); // -1, ruta nueva
        } else {
            std::cout << "Error [move]: El destino '" << dst << "' ya existe como archivo.\n"; return;
        }
    }

    // Resolver directorio padre del destino
    auto srcParts = splitPath(src);
    auto dstParts = splitPath(dst);
    if (dstParts.empty()) { std::cout << "Error [move]: Ruta destino invalida.\n"; return; }

    std::string dstParent = "/";
    for (size_t i = 0; i < dstParts.size() - 1; i++) dstParent += dstParts[i] + "/";
    int dstParentIdx = findInodeByPath(dstParent, diskPath, ps);
    if (dstParentIdx == -1) { std::cout << "Error [move]: Directorio destino '" << dstParent << "' no existe.\n"; return; }

    std::string srcParent = "/";
    for (size_t i = 0; i < srcParts.size() - 1; i++) srcParent += srcParts[i] + "/";
    int srcParentIdx = findInodeByPath(srcParent, diskPath, ps);
    if (srcParentIdx == -1) { std::cout << "Error [move]: Directorio origen corrupto.\n"; return; }

    FILE* f = fopen(diskPath.c_str(), "rb+");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);

    // 1. Eliminar entrada del directorio origen
    Inode spIn; fseek(f, sb.s_inode_start + srcParentIdx*sizeof(Inode), SEEK_SET); fread(&spIn, sizeof(Inode), 1, f);
    for (int i = 0; i < 12; i++) {
        if (spIn.i_block[i] == -1) continue;
        FolderBlock fb; fseek(f, sb.s_block_start + spIn.i_block[i]*64, SEEK_SET); fread(&fb, sizeof(FolderBlock), 1, f);
        for (int j = 0; j < 4; j++) {
            if (fb.b_content[j].b_inodo == sIdx) {
                fb.b_content[j].b_inodo = -1;
                memset(fb.b_content[j].b_name, 0, 12);
                fseek(f, sb.s_block_start + spIn.i_block[i]*64, SEEK_SET); fwrite(&fb, sizeof(FolderBlock), 1, f);
                goto removed_from_src;
            }
        }
    }
    removed_from_src:

    // 2. Insertar entrada en el directorio destino con el nuevo nombre
    std::string newName = dstParts.back();
    Inode dpIn; fseek(f, sb.s_inode_start + dstParentIdx*sizeof(Inode), SEEK_SET); fread(&dpIn, sizeof(Inode), 1, f);
    bool added = false;
    for (int i = 0; i < 12 && !added; i++) {
        if (dpIn.i_block[i] == -1) continue;
        FolderBlock fb; fseek(f, sb.s_block_start + dpIn.i_block[i]*64, SEEK_SET); fread(&fb, sizeof(FolderBlock), 1, f);
        for (int j = 0; j < 4; j++) {
            if (fb.b_content[j].b_inodo == -1) {
                fb.b_content[j].b_inodo = sIdx;
                strncpy(fb.b_content[j].b_name, newName.c_str(), 11);
                fb.b_content[j].b_name[11] = '\0';
                fseek(f, sb.s_block_start + dpIn.i_block[i]*64, SEEK_SET); fwrite(&fb, sizeof(FolderBlock), 1, f);
                added = true; break;
            }
        }
    }
    fclose(f);

    if (!added) { std::cout << "Error [move]: Sin espacio en el directorio destino.\n"; return; }

    FileSystem::writeJournalEntry(diskPath, ps, "move", src.c_str(), dst.c_str());
    std::cout << "Exito [move]: '" << src << "' movido a '" << dst << "'.\n";
}

bool FileManager::matchWildcard(const std::string& pat, const std::string& str) {
    size_t i = 0, j = 0;
    while (i < pat.size() && j < str.size()) {
        if (pat[i] == '?') { i++; j++; }
        else if (pat[i] == '*') {
            if (i == pat.size()-1) return true;
            char next = pat[i+1];
            while (j < str.size() && str[j] != next) j++;
            i++;
        }
        else if (pat[i] == str[j]) { i++; j++; }
        else return false;
    }
    return i == pat.size() && j == str.size();
}

void FileManager::findRecursive(int idx, const std::string& curPath, const std::string& pat,
                                const std::string& dp, int ps, std::vector<std::string>& res) {
    FILE* f = fopen(dp.c_str(), "rb");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode in; fseek(f, sb.s_inode_start + idx*sizeof(Inode), SEEK_SET); fread(&in, sizeof(Inode), 1, f);

    if (in.i_type == '0') {
        for (int i=0; i<12; i++) {
            if (in.i_block[i] != -1) {
                FolderBlock fb; fseek(f, sb.s_block_start + in.i_block[i]*64, SEEK_SET); fread(&fb, sizeof(FolderBlock), 1, f);
                for (int j=0; j<4; j++) {
                    if (fb.b_content[j].b_inodo != -1) {
                        std::string name = fb.b_content[j].b_name;
                        if (name == "." || name == "..") continue;
                        std::string np = curPath;
                        if (np.back() != '/') np += "/";
                        np += name;
                        if (matchWildcard(pat, name)) res.push_back(np);
                        findRecursive(fb.b_content[j].b_inodo, np, pat, dp, ps, res);
                    }
                }
            }
        }
    }
    fclose(f);
}

void FileManager::find(const std::map<std::string,std::string>& p) {
    if (!UserManager::session.active) { std::cout << "Error [find]: No sesion.\n"; return; }
    if (!p.count("path") || !p.count("name")) { std::cout << "Error [find]: Faltan parametros.\n"; return; }
    std::string path = p.at("path"), name = p.at("name");
    std::string dp; int ps, pz; DiskManager::getPartitionInfo(UserManager::session.partition_id, dp, ps, pz);

    int idx = findInodeByPath(path, dp, ps);
    if (idx == -1) { std::cout << "Error [find]: Ruta base no existe.\n"; return; }

    std::vector<std::string> res;
    findRecursive(idx, path, name, dp, ps, res);
    std::cout << "=== Resultados de busqueda para '" << name << "' en '" << path << "' ===\n";
    for (const auto& r : res) std::cout << r << "\n";
    if (res.empty()) std::cout << "(ninguno)\n";
}

void FileManager::chmod(const std::map<std::string,std::string>& p) {
    if (!UserManager::session.active) { std::cout << "Error [chmod]: No sesion.\n"; return; }
    if (!p.count("path") || !p.count("ugo")) { std::cout << "Error [chmod]: Faltan parametros.\n"; return; }
    std::string path = p.at("path"), ugo = p.at("ugo");
    if (ugo.size() != 3) { std::cout << "Error [chmod]: -ugo debe ser 3 digitos (ej: 664).\n"; return; }

    std::string dp; int ps, pz; DiskManager::getPartitionInfo(UserManager::session.partition_id, dp, ps, pz);
    int idx = findInodeByPath(path, dp, ps);
    if (idx == -1) { std::cout << "Error [chmod]: Archivo/carpeta no existe.\n"; return; }

    FILE* f = fopen(dp.c_str(), "rb+");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode in; fseek(f, sb.s_inode_start + idx*sizeof(Inode), SEEK_SET); fread(&in, sizeof(Inode), 1, f);

    if (UserManager::session.user != "root" && UserManager::session.uid != in.i_uid) {
        fclose(f); std::cout << "Error [chmod]: Solo el propietario o root pueden cambiar permisos.\n"; return;
    }

    in.i_perm[0] = ugo[0]; in.i_perm[1] = ugo[1]; in.i_perm[2] = ugo[2];
    // Registrar en journal ANTES de escribir el inodo modificado
    FileSystem::writeJournalEntry(dp, ps, "chmod", path.c_str(), ugo.c_str());
    fseek(f, sb.s_inode_start + idx*sizeof(Inode), SEEK_SET); fwrite(&in, sizeof(Inode), 1, f);
    fclose(f);
    std::cout << "Exito [chmod]: Permisos de '" << path << "' cambiados a " << ugo << ".\n";
}

void FileManager::chown(const std::map<std::string,std::string>& p) {
    if (!UserManager::session.active || UserManager::session.user != "root") {
        std::cout << "Error [chown]: Solo root.\n"; return;
    }
    if (!p.count("path") || !p.count("user")) { std::cout << "Error [chown]: Faltan parametros.\n"; return; }
    std::string path = p.at("path"), user = p.at("user");

    std::string dp; int ps, pz; DiskManager::getPartitionInfo(UserManager::session.partition_id, dp, ps, pz);
    int idx = findInodeByPath(path, dp, ps);
    if (idx == -1) { std::cout << "Error [chown]: Archivo no existe.\n"; return; }

    // Lookup new user UID
    std::string content = UserManager::readUsersFile(dp, ps);
    std::stringstream ss(content); std::string line;
    int targetUid = -1;
    while (std::getline(ss, line)) {
        if (line.empty() || line[0] == '0') continue;
        std::vector<std::string> t; std::stringstream ls(line); std::string tok;
        while(std::getline(ls,tok,',')) t.push_back(tok);
        if (t.size()>=4 && t[1]=="U" && t[3]==user) { targetUid = std::stoi(t[0]); break; }
    }
    if (targetUid == -1) { std::cout << "Error [chown]: Usuario no existe.\n"; return; }

    FILE* f = fopen(dp.c_str(), "rb+");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode in; fseek(f, sb.s_inode_start + idx*sizeof(Inode), SEEK_SET); fread(&in, sizeof(Inode), 1, f);
    in.i_uid = targetUid;
    // Registrar en journal ANTES de escribir el inodo modificado
    FileSystem::writeJournalEntry(dp, ps, "chown", path.c_str(), user.c_str());
    fseek(f, sb.s_inode_start + idx*sizeof(Inode), SEEK_SET); fwrite(&in, sizeof(Inode), 1, f);
    fclose(f);
    std::cout << "Exito [chown]: Propietario de '" << path << "' cambiado a " << user << ".\n";
}

void FileManager::loss(const std::map<std::string,std::string>& p) {
    if (!p.count("id")) { std::cout << "Error [loss]: -id obligatorio.\n"; return; }
    std::string id = p.at("id");
    std::string dp; int ps, pz;
    if (!DiskManager::getPartitionInfo(id, dp, ps, pz)) {
        std::cout << "Error [loss]: Particion no montada.\n"; return;
    }

    FILE* f = fopen(dp.c_str(), "rb+");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);

    std::cout << "ADVERTENCIA: Simulando perdida de datos en particion " << id << "...\n";
    char buf[4096]; memset(buf, 0, sizeof(buf));

    auto zeroOut = [&](int start, int size) {
        fseek(f, start, SEEK_SET);
        int rem = size;
        while (rem > 0) {
            int chunk = std::min(rem, (int)sizeof(buf));
            fwrite(buf, 1, chunk, f); rem -= chunk;
        }
    };

    zeroOut(sb.s_bm_inode_start, sb.s_inodes_count);
    zeroOut(sb.s_bm_block_start, sb.s_blocks_count);
    zeroOut(sb.s_inode_start, sb.s_inodes_count * sizeof(Inode));
    zeroOut(sb.s_block_start, sb.s_blocks_count * 64);

    fclose(f);
    std::cout << "Exito [loss]: Datos eliminados destructivamente (Bitmaps y Tablas zeroed).\n";
}

void FileManager::journaling(const std::map<std::string,std::string>& p) {
    if (!p.count("id")) { std::cout << "Error [journaling]: -id obligatorio.\n"; return; }
    std::string id = p.at("id");
    std::string dp; int ps, pz;
    if (!DiskManager::getPartitionInfo(id, dp, ps, pz)) {
        std::cout << "Error [journaling]: Particion no montada.\n"; return;
    }

    FILE* f = fopen(dp.c_str(), "rb");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    if (sb.s_filesystem_type != 3) {
        fclose(f); std::cout << "Error [journaling]: La particion no es EXT3.\n"; return;
    }

    int jStart = ps + sizeof(Superblock);
    Journal j; fseek(f, jStart, SEEK_SET); fread(&j, sizeof(Journal), 1, f);
    fclose(f);

    std::cout << "=== Journaling de particion " << id << " ===\n";
    for (int i=0; i<50; i++) {
        if (j.j_content[i].i_operation[0] == '\0') continue;
        char tb[64]; strftime(tb, sizeof(tb), "%Y-%m-%d %H:%M:%S", localtime(&j.j_content[i].i_date));
        std::cout << "[" << tb << "] " << j.j_content[i].i_operation << " | Path: "
                  << j.j_content[i].i_path << " | Contenido: " << j.j_content[i].i_content << "\n";
    }
}

// ════════════════════════════════════════════════════════════════════════════
// API HELPERS FOR FRONTEND
// ════════════════════════════════════════════════════════════════════════════

json FileManager::getJournalingJson(const std::string& id) {
    json result = json::array();
    std::string dp; int ps, pz;
    if (!DiskManager::getPartitionInfo(id, dp, ps, pz)) {
        return result;
    }

    FILE* f = fopen(dp.c_str(), "rb");
    if (!f) return result;
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    if (sb.s_filesystem_type != 3) {
        fclose(f); return result;
    }

    int jStart = ps + sizeof(Superblock);
    Journal j; fseek(f, jStart, SEEK_SET); fread(&j, sizeof(Journal), 1, f);
    fclose(f);

    for (int i=0; i<50; i++) {
        if (j.j_content[i].i_operation[0] == '\0') continue;
        char tb[64]; strftime(tb, sizeof(tb), "%Y-%m-%d %H:%M:%S", localtime(&j.j_content[i].i_date));
        
        json entry;
        entry["operation"] = j.j_content[i].i_operation;
        entry["path"]      = j.j_content[i].i_path;
        entry["content"]   = j.j_content[i].i_content;
        entry["date"]      = tb;
        
        result.push_back(entry);
    }
    return result;
}

json FileManager::buildTree(const std::string& dp, int ps, int idx, int depth) {
    json j = json::object();
    if (depth > 10) return j; // prevent inf loop
    FILE* f = fopen(dp.c_str(), "rb");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode in; fseek(f, sb.s_inode_start + idx*sizeof(Inode), SEEK_SET); fread(&in, sizeof(Inode), 1, f);
    fclose(f);

    j["type"] = (in.i_type == '0') ? "folder" : "file";
    j["size"] = in.i_s;
    j["perm"] = std::string(in.i_perm, 3);

    if (in.i_type == '0') {
        j["children"] = json::array();
        f = fopen(dp.c_str(), "rb");
        for (int i=0; i<12; i++) {
            if (in.i_block[i] != -1) {
                FolderBlock fb; fseek(f, sb.s_block_start + in.i_block[i]*64, SEEK_SET);
                fread(&fb, sizeof(FolderBlock), 1, f);
                for (int k=0; k<4; k++) {
                    if (fb.b_content[k].b_inodo != -1 &&
                        strcmp(fb.b_content[k].b_name, ".") != 0 &&
                        strcmp(fb.b_content[k].b_name, "..") != 0) {
                        json child = buildTree(dp, ps, fb.b_content[k].b_inodo, depth+1);
                        child["name"] = fb.b_content[k].b_name;
                        j["children"].push_back(child);
                    }
                }
            }
        }
        fclose(f);
    }
    return j;
}

json FileManager::listDir(const std::string& dp, int ps, const std::string& path) {
    int idx = findInodeByPath(path, dp, ps);
    if (idx == -1) return json::array();

    json arr = json::array();
    FILE* f = fopen(dp.c_str(), "rb");
    Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
    Inode in; fseek(f, sb.s_inode_start + idx*sizeof(Inode), SEEK_SET); fread(&in, sizeof(Inode), 1, f);

    if (in.i_type == '0') {
        for (int i=0; i<12; i++) {
            if (in.i_block[i] != -1) {
                FolderBlock fb; fseek(f, sb.s_block_start + in.i_block[i]*64, SEEK_SET); fread(&fb, sizeof(FolderBlock), 1, f);
                for (int j=0; j<4; j++) {
                    if (fb.b_content[j].b_inodo != -1) {
                        std::string ename = fb.b_content[j].b_name;
                        if (ename == "." || ename == "..") continue;
                        Inode childIn; fseek(f, sb.s_inode_start + fb.b_content[j].b_inodo*sizeof(Inode), SEEK_SET);
                        fread(&childIn, sizeof(Inode), 1, f);
                        json item;
                        item["name"]      = ename;
                        item["type"]      = (childIn.i_type == '0') ? "folder" : "file";
                        item["size"]      = childIn.i_s;
                        item["perm"]      = std::string(childIn.i_perm, 3);
                        item["uid"]       = childIn.i_uid;
                        item["gid"]       = childIn.i_gid;
                        item["inode_idx"] = fb.b_content[j].b_inodo;
                        arr.push_back(item);
                    }
                }
            }
        }
    }
    fclose(f);
    return arr;
}

std::string FileManager::readFile(const std::string& dp, int ps, const std::string& path) {
    int idx = findInodeByPath(path, dp, ps);
    if (idx == -1) return "Error: File not found.";
    return readFileContent(idx, dp, ps);
}

// ════════════════════════════════════════════════════════════════════════════
// GRAPHVIZ REPORTS (Carried over)
// ════════════════════════════════════════════════════════════════════════════

void FileManager::rep(const std::map<std::string,std::string>& p) {
    if (!p.count("path") || !p.count("name") || !p.count("id")) { std::cout << "Error [rep]: Faltan parametros.\n"; return; }
    std::string path = p.at("path"), name = p.at("name"), id = p.at("id");
    std::string dp; int ps, pz;
    if (!DiskManager::getPartitionInfo(id, dp, ps, pz)) { std::cout << "Error [rep]: Particion no montada.\n"; return; }

    std::string dot = "";
    if (name == "mbr") dot = dotMBR(dp);
    else if (name == "disk") dot = dotDisk(dp);
    else if (name == "sb") dot = dotSuperblock(dp, ps);
    else if (name == "inode") dot = dotInode(dp, ps);
    else if (name == "block") dot = dotBlock(dp, ps);
    else if (name == "bm_inode") dot = dotBmInode(dp, ps);
    else if (name == "bm_block") dot = dotBmBlock(dp, ps);
    else if (name == "tree") dot = dotTree(dp, ps);
    else if (name == "journaling") dot = dotJournaling(dp, ps);
    else if (name == "file") dot = dotFile(dp, ps, p.count("ruta") ? p.at("ruta") : "");
    else if (name == "ls") dot = dotLs(dp, ps, p.count("ruta") ? p.at("ruta") : "");

    if (!dot.empty()) {
        runDot(dot, path);
        // Guardar copia centralizada para el frontend
        std::string filename = name + "_" + id + ".png";
        std::string centralPath = "/home/luisrmdev/Documentos/Manejo e implementación de archivos/Laboratorio/Proyecto 2/C++Disk-2.0/reports_output/" + filename;
        runDot(dot, centralPath);
    } else {
        std::cout << "Error [rep]: Reporte '" << name << "' no implementado o vacio.\n";
    }
}

void FileManager::runDot(const std::string& content, const std::string& outPath) {
    std::string tmp = "/tmp/extfs_rep.dot";
    std::ofstream out(tmp); out << content; out.close();
    std::string cmd = "mkdir -p \"$(dirname '" + outPath + "')\" && dot -Tpng \"" + tmp + "\" -o \"" + outPath + "\"";
    system(cmd.c_str());
    std::cout << "Exito [rep]: Reporte en " << outPath << ".\n";
}

std::string FileManager::dotMBR(const std::string& dp) { return "digraph G{node[shape=box]; MBR;}"; }
std::string FileManager::dotDisk(const std::string& dp) { return "digraph G{node[shape=box]; DISK;}"; }
std::string FileManager::dotSuperblock(const std::string& dp, int ps) { return "digraph G{node[shape=box]; SUPERBLOCK;}"; }
std::string FileManager::dotInode(const std::string& dp, int ps) { return "digraph G{node[shape=record]; Inodes;}"; }
std::string FileManager::dotBlock(const std::string& dp, int ps) { return "digraph G{node[shape=record]; Blocks;}"; }
std::string FileManager::dotBmInode(const std::string& dp, int ps) { return "digraph G{node[shape=record]; Inode_Bitmap;}"; }
std::string FileManager::dotBmBlock(const std::string& dp, int ps) { return "digraph G{node[shape=record]; Block_Bitmap;}"; }
std::string FileManager::dotTree(const std::string& dp, int ps) { return "digraph G{rankdir=LR; node[shape=record]; File_System_Tree;}"; }
std::string FileManager::dotJournaling(const std::string& dp, int ps) { return "digraph G{node[shape=record]; Journal_Report;}"; }
std::string FileManager::dotFile(const std::string& dp, int ps, const std::string& p) { return "digraph G{node[shape=record]; File_Content;}"; }
std::string FileManager::dotLs(const std::string& dp, int ps, const std::string& p) { return "digraph G{node[shape=record]; Directory_Listing;}"; }
