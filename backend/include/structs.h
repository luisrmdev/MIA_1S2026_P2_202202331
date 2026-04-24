#ifndef STRUCTS_H
#define STRUCTS_H

#include <cstdint>
#include <ctime>

#pragma pack(push, 1)

// ─── Partition ────────────────────────────────────────────────────────────────
struct Partition {
    char part_status;       // '0' inactive, '1' active
    char part_type;         // 'P' primary, 'E' extended, 'L' logical
    char part_fit;          // 'B' best, 'F' first, 'W' worst
    int  part_start;        // byte offset in disk file
    int  part_s;            // size in bytes
    char part_name[16];
    int  part_correlative;  // starts at 0; -1 if unused
    char part_id[4];        // e.g. "261A\0" (null-terminated within 4 bytes)
};

// ─── MBR ─────────────────────────────────────────────────────────────────────
struct MBR {
    int       mbr_tamano;
    time_t    mbr_fecha_creacion;
    int       mbr_dsk_signature;
    char      dsk_fit;
    Partition mbr_partitions[4];
};

// ─── EBR (Extended Boot Record – linked list of logical partitions) ───────────
struct EBR {
    char part_mount;    // '0' / '1'
    char part_fit;
    int  part_start;
    int  part_s;
    int  part_next;     // -1 if no next
    char part_name[16];
};

// ─── Superblock ──────────────────────────────────────────────────────────────
struct Superblock {
    int    s_filesystem_type;   // 2 = EXT2, 3 = EXT3
    int    s_inodes_count;
    int    s_blocks_count;
    int    s_free_blocks_count;
    int    s_free_inodes_count;
    time_t s_mtime;             // last mount time
    time_t s_umtime;            // last unmount time
    int    s_mnt_count;
    int    s_magic;             // 0xEF53
    int    s_inode_s;           // sizeof(Inode)
    int    s_block_s;           // 64
    int    s_first_ino;         // next free inode index
    int    s_first_blo;         // next free block index
    int    s_bm_inode_start;    // byte offset in disk file
    int    s_bm_block_start;
    int    s_inode_start;
    int    s_block_start;
};

// ─── Journaling (EXT3 only) ──────────────────────────────────────────────────
struct Information {
    char   i_operation[10];
    char   i_path[32];
    char   i_content[64];
    time_t i_date;
};
// sizeof(Information) = 10 + 32 + 64 + 8 = 114 bytes

struct Journal {
    int         j_count;        // number of valid entries (0..50)
    Information j_content[50]; // fixed 50 slots
};
// sizeof(Journal) = 4 + 50*114 = 5704 bytes

// ─── Inode ───────────────────────────────────────────────────────────────────
struct Inode {
    int    i_uid;
    int    i_gid;
    int    i_s;             // file size in bytes
    time_t i_atime;         // last access
    time_t i_ctime;         // creation
    time_t i_mtime;         // last modification
    int    i_block[15];     // 0-11 direct, 12 single-indirect, 13 double, 14 triple; -1 = free
    char   i_type;          // '0' directory, '1' file
    char   i_perm[3];       // e.g. "664"
};

// ─── Blocks (all 64 bytes) ───────────────────────────────────────────────────
struct FolderContent {
    char b_name[12];
    int  b_inodo;   // inode index, -1 = free
};

struct FolderBlock {
    FolderContent b_content[4];
};
// sizeof = 4*(12+4) = 64 ✓

struct FileBlock {
    char b_content[64];
};
// sizeof = 64 ✓

struct PointerBlock {
    int b_pointers[16];
};
// sizeof = 16*4 = 64 ✓

#pragma pack(pop)

#endif // STRUCTS_H
