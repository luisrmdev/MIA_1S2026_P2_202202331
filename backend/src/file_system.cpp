#include "../include/file_system.h"
#include "../include/disk_manager.h"
#include "../include/file_manager.h"
#include <iostream>
#include <cstring>
#include <cmath>
#include <algorithm>

// ─── mkfs ────────────────────────────────────────────────────────────────────
void FileSystem::mkfs(const std::map<std::string,std::string>& p) {
    if (!p.count("id")) {
        std::cout << "Error [mkfs]: -id obligatorio.\n"; return;
    }

    std::string id = p.at("id");
    int fsType = 2;
    if (p.count("fs")) {
        std::string fs = p.at("fs");
        std::transform(fs.begin(), fs.end(), fs.begin(), ::tolower);
        if      (fs == "3fs") fsType = 3;
        else if (fs == "2fs") fsType = 2;
        else { std::cout << "Error [mkfs]: -fs debe ser 2fs o 3fs.\n"; return; }
    }

    std::string diskPath; int partStart, partSize;
    if (!DiskManager::getPartitionInfo(id, diskPath, partStart, partSize)) {
        std::cout << "Error [mkfs]: Particion " << id << " no montada.\n"; return;
    }

    // ── Compute n ─────────────────────────────────────────────────────────────
    // EXT2: n = floor((partSize - sizeof(SB)) / (4 + sizeof(Inode) + 3*64))
    // EXT3: n = floor((partSize - sizeof(SB) - sizeof(Journal)) / (4 + sizeof(Inode) + 3*64))
    int denominator = 4 + (int)sizeof(Inode) + 3 * 64;
    int overhead    = (int)sizeof(Superblock);
    if (fsType == 3) overhead += (int)sizeof(Journal);

    int n = (int)floor((double)(partSize - overhead) / (double)denominator);
    if (n <= 2) {
        std::cout << "Error [mkfs]: Particion demasiado pequena para formatear.\n"; return;
    }

    // ── Build Superblock ──────────────────────────────────────────────────────
    Superblock sb; memset(&sb, 0, sizeof(Superblock));
    sb.s_filesystem_type  = fsType;
    sb.s_inodes_count     = n;
    sb.s_blocks_count     = 3 * n;
    sb.s_free_inodes_count= n;
    sb.s_free_blocks_count= 3 * n;
    sb.s_mtime            = time(nullptr);
    sb.s_umtime           = time(nullptr);
    sb.s_mnt_count        = 1;
    sb.s_magic            = 0xEF53;
    sb.s_inode_s          = (int)sizeof(Inode);
    sb.s_block_s          = 64;
    sb.s_first_ino        = 0;
    sb.s_first_blo        = 0;

    // Layout: [SB] [Journal?] [BMInode(n)] [BMBlock(3n)] [InodeTable(n)] [BlockTable(3n*64)]
    int sbStart      = partStart;
    int journalStart = sbStart + (int)sizeof(Superblock);
    int bmInodeStart, bmBlockStart, inodeStart, blockStart;

    if (fsType == 3) {
        bmInodeStart = journalStart + (int)sizeof(Journal);
    } else {
        bmInodeStart = journalStart;
    }
    bmBlockStart = bmInodeStart + n;
    inodeStart   = bmBlockStart + 3 * n;
    blockStart   = inodeStart   + n * (int)sizeof(Inode);

    sb.s_bm_inode_start = bmInodeStart;
    sb.s_bm_block_start = bmBlockStart;
    sb.s_inode_start    = inodeStart;
    sb.s_block_start    = blockStart;

    FILE* f = fopen(diskPath.c_str(), "rb+");
    if (!f) { std::cout << "Error [mkfs]: No se pudo abrir disco.\n"; return; }

    // ── Write Superblock ──────────────────────────────────────────────────────
    fseek(f, sbStart, SEEK_SET);
    fwrite(&sb, sizeof(Superblock), 1, f);

    // ── Write Journal (EXT3) ──────────────────────────────────────────────────
    if (fsType == 3) {
        Journal journal; memset(&journal, 0, sizeof(Journal));
        journal.j_count = 0;
        fseek(f, journalStart, SEEK_SET);
        fwrite(&journal, sizeof(Journal), 1, f);
    }

    // ── Clear bitmaps with '0' ────────────────────────────────────────────────
    auto clearBitmap = [&](int start, int count) {
        char buf[4096]; memset(buf, '0', sizeof(buf));
        fseek(f, start, SEEK_SET);
        int rem = count;
        while (rem > 0) {
            int chunk = std::min(rem, (int)sizeof(buf));
            fwrite(buf, 1, chunk, f);
            rem -= chunk;
        }
    };
    clearBitmap(bmInodeStart, n);
    clearBitmap(bmBlockStart, 3 * n);

    // ── Clear inode table ────────────────────────────────────────────────────
    {
        Inode empty; memset(&empty, 0, sizeof(Inode));
        for (int i = 0; i < 15; i++) empty.i_block[i] = -1;
        fseek(f, inodeStart, SEEK_SET);
        for (int i = 0; i < n; i++) fwrite(&empty, sizeof(Inode), 1, f);
    }

    // ── Clear block table ────────────────────────────────────────────────────
    {
        char zero[64]; memset(zero, 0, 64);
        fseek(f, blockStart, SEEK_SET);
        for (int i = 0; i < 3 * n; i++) fwrite(zero, 64, 1, f);
    }

    // ── Inode 0: root directory '/' ──────────────────────────────────────────
    Inode inodeRoot; memset(&inodeRoot, 0, sizeof(Inode));
    inodeRoot.i_uid = 1; inodeRoot.i_gid = 1; inodeRoot.i_s = 0;
    inodeRoot.i_atime = inodeRoot.i_ctime = inodeRoot.i_mtime = time(nullptr);
    for (int i = 0; i < 15; i++) inodeRoot.i_block[i] = -1;
    inodeRoot.i_type   = '0'; // directory
    inodeRoot.i_perm[0]='6'; inodeRoot.i_perm[1]='6'; inodeRoot.i_perm[2]='4';
    inodeRoot.i_block[0] = 0; // block 0

    // ── Block 0: root folder block with '.', '..', 'users.txt' ──────────────
    FolderBlock rootBlock;
    for (int i = 0; i < 4; i++) {
        memset(rootBlock.b_content[i].b_name, 0, 12);
        rootBlock.b_content[i].b_inodo = -1;
    }
    strncpy(rootBlock.b_content[0].b_name, ".", 11);
    rootBlock.b_content[0].b_inodo = 0;
    strncpy(rootBlock.b_content[1].b_name, "..", 11);
    rootBlock.b_content[1].b_inodo = 0;
    strncpy(rootBlock.b_content[2].b_name, "users.txt", 11);
    rootBlock.b_content[2].b_inodo = 1;

    // ── Inode 1: /users.txt ──────────────────────────────────────────────────
    std::string usersContent = "1,G,root\n1,U,root,root,123\n";
    Inode inodeUsers; memset(&inodeUsers, 0, sizeof(Inode));
    inodeUsers.i_uid = 1; inodeUsers.i_gid = 1;
    inodeUsers.i_s   = (int)usersContent.size();
    inodeUsers.i_atime = inodeUsers.i_ctime = inodeUsers.i_mtime = time(nullptr);
    for (int i = 0; i < 15; i++) inodeUsers.i_block[i] = -1;
    inodeUsers.i_type   = '1'; // file
    inodeUsers.i_perm[0]='6'; inodeUsers.i_perm[1]='6'; inodeUsers.i_perm[2]='4';
    inodeUsers.i_block[0] = 1; // block 1

    // ── Block 1: users.txt content ───────────────────────────────────────────
    FileBlock usersBlock; memset(usersBlock.b_content, 0, 64);
    strncpy(usersBlock.b_content, usersContent.c_str(), 63);

    // ── Write all structures ──────────────────────────────────────────────────
    // Bitmaps: mark inodes 0,1 and blocks 0,1 as used
    char one = '1';
    fseek(f, bmInodeStart, SEEK_SET); fwrite(&one, 1, 1, f); fwrite(&one, 1, 1, f);
    fseek(f, bmBlockStart, SEEK_SET); fwrite(&one, 1, 1, f); fwrite(&one, 1, 1, f);

    fseek(f, inodeStart, SEEK_SET);
    fwrite(&inodeRoot,  sizeof(Inode), 1, f);
    fwrite(&inodeUsers, sizeof(Inode), 1, f);

    fseek(f, blockStart, SEEK_SET);
    fwrite(&rootBlock,  sizeof(FolderBlock), 1, f);
    fseek(f, blockStart + 64, SEEK_SET);
    fwrite(&usersBlock, sizeof(FileBlock),   1, f);

    // Update superblock free counts
    sb.s_free_inodes_count -= 2;
    sb.s_free_blocks_count -= 2;
    sb.s_first_ino = 2;
    sb.s_first_blo = 2;
    fseek(f, sbStart, SEEK_SET);
    fwrite(&sb, sizeof(Superblock), 1, f);

    fclose(f);

    // Write initial mkfs journal entry for EXT3
    if (fsType == 3) {
        writeJournalEntry(diskPath, partStart, "mkfs", "/", "");
    }

    std::cout << "Exito [mkfs]: Particion " << id << " formateada como EXT"
              << fsType << " (n=" << n << ").\n";
}

// ─── writeJournalEntry ───────────────────────────────────────────────────────
void FileSystem::writeJournalEntry(const std::string& diskPath, int partStart,
                                   const char* operation,
                                   const char* path,
                                   const char* content) {
    FILE* f = fopen(diskPath.c_str(), "rb+");
    if (!f) return;

    Superblock sb;
    fseek(f, partStart, SEEK_SET);
    fread(&sb, sizeof(Superblock), 1, f);

    if (sb.s_filesystem_type != 3) { fclose(f); return; }

    int journalStart = partStart + (int)sizeof(Superblock);
    Journal journal;
    fseek(f, journalStart, SEEK_SET);
    fread(&journal, sizeof(Journal), 1, f);

    int idx = journal.j_count % 50; // circular buffer
    Information& info = journal.j_content[idx];
    memset(&info, 0, sizeof(Information));
    strncpy(info.i_operation, operation, 9);
    strncpy(info.i_path,      path,      31);
    strncpy(info.i_content,   content,   63);
    info.i_date = time(nullptr);

    if (journal.j_count < 50) journal.j_count++;

    fseek(f, journalStart, SEEK_SET);
    fwrite(&journal, sizeof(Journal), 1, f);
    fclose(f);
}
