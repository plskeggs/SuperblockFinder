#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <time.h>
#include "time64.h"
#include "ext4.h"

#define VERBOSE 1
#define SUPER_VERBOSE 0

#define MIB 1048576L
#define GIB (MIB * 1024L)

long block_size;
long cluster_size;
uint32_t max_time;
uint8_t found_uuid[16];
bool print_max_time_only = true;

bool is_good_string(char *s, int size)
{
    while (*s && size) {
        if (!isascii(*s)) {
            return false;
        }
        s++;
        size--;
    }
    return true;
}

bool is_good_sb(struct ext4_super_block *sb, long offset)
{
    long block_num;
    long group_num;
    int pc;
    long bs;
    long cs;

    if (!sb) {
        if (VERBOSE) {
            printf("sb is NULL!\n");
        }
        return false;
    }
    if (sb->s_magic != EXT4_SUPER_MAGIC) {
        if (SUPER_VERBOSE) {
            printf("Bad magic: 0x%04X != 0x%04X\n", sb->s_magic, EXT4_SUPER_MAGIC);
        }
        return false;
    }
    if (!is_good_string(sb->s_volume_name, EXT4_LABEL_MAX)) {
        if (SUPER_VERBOSE) {
            printf("s_volume_name not valid: %s\n", sb->s_volume_name);
        }
        return false;
    }
    if (!is_good_string(sb->s_last_mounted, 64)) {
        if (SUPER_VERBOSE) {
            printf("s_last_mounted not valid: %s\n", sb->s_last_mounted);
        }
        return false;
    }
    if ((pc = __builtin_popcount(sb->s_log_block_size)) != 1) {
        if (VERBOSE) {
            printf("s_log_block_size not power of 2: %d\n", pc);
        }
        return false;
    }
    if ((pc = __builtin_popcount(sb->s_blocks_per_group)) != 1) {
        if (VERBOSE) {
            printf("s_blocks_per_group not power of 2: %d\n", pc);
        }
        return false;
    }

    bs = 1 << (sb->s_log_block_size + 10);
    if (!block_size) {
        block_size = bs;
    }
    else if (bs != block_size) {
        printf("block size changed from %ld to %ld!\n", block_size, bs);
        block_size = bs;
    }
    cs = 1 << (sb->s_log_cluster_size + 10);
    if (!cluster_size) {
        cluster_size = cs;
    }
    else if (cs != cluster_size) {
        printf("cluster size changed from %ld to %ld!\n", cluster_size, cs);
        cluster_size = cs;
    }

    block_num = offset / block_size;
    group_num = block_num / sb->s_blocks_per_group;

    if (sb->s_block_group_nr != group_num) {
        if (VERBOSE) {
            printf("s_block_group_nr %d != group_num %ld; block_size %ld, block %ld, offset %ld\n",
                   sb->s_block_group_nr, group_num, block_size, block_num, offset);
        }
    }
    return true;
}

bool is_newer_sb(struct ext4_super_block *sb)
{
    bool newer = false;

    if (sb->s_mtime > max_time) {
        max_time = sb->s_mtime;
        newer = true;
    }
    if (sb->s_wtime > max_time) {
        max_time = sb->s_wtime;
        newer = true;
    }
    if (sb->s_mkfs_time > max_time) {
        max_time = sb->s_mkfs_time;
        newer = true;
    }
    return newer;
}

bool is_different_uuid(uint8_t *new_uuid)
{
    bool ret = memcmp(new_uuid, found_uuid, 16) != 0;

    if (ret) {
        memcpy(found_uuid, new_uuid, 16);
    }
}

#define PRAFIELD(_x_) printf("%35s: %ld\n", (#_x_), _x_)
#define PRFIELD(_x_) printf("%35s: %d\n", (#_x_), sb->_x_)
#define PRSTRFIELD(_x_) printf("%35s: %.*s\n", (#_x_), (int)sizeof(sb->_x_), sb->_x_)

int print_time(char *name, uint32_t lo, uint8_t hi)
{
    time_t the_time = /*(time_t)hi << 32 +*/ (time_t)lo;

    if (!the_time) {
        if (SUPER_VERBOSE) {
            printf("Time field %s is empty: hi:%u, lo:%u\n", name, hi, lo);
        }
        return 0;
    }
    struct tm *the_tm = localtime(&the_time);

    if (!the_tm) {
        printf("Could not create tm struct!\n");
        return 0;
    }

    char *the_time_str = asctime(the_tm);
    
    if (!the_time_str) {
        printf("Could not create asctime!\n");
        return 0;
    }
    printf("%35s: %s", name, the_time_str);
    return 1;
}

int print_sb(struct ext4_super_block *sb, long offset)
{
    int i;
    long block_num;
    long group_num;
    long capacity;

    if (!sb) {
        return 0;
    }
    block_num = offset / block_size;
    group_num = block_num / sb->s_blocks_per_group;
    capacity = sb->s_blocks_count_lo * block_size;

    printf("\nFound superblock at offset: %ld bytes, %ld MiB, %ld GiB; sector %ld, block %ld, group %ld\n",
           offset, offset / MIB, offset / GIB,
           offset / 512, block_num, group_num);
    printf("Ext4 capacity: %ld bytes, %ld MiB, %ld GiB\n",
           capacity, capacity / MIB, capacity / GIB);

    printf("%35s: ", "s_uuid");
    for (i = 0; i < 16; i++) {
        printf("%02x", sb->s_uuid[i]);
    }
    printf("\n");
    PRFIELD(s_inodes_count);
    PRFIELD(s_blocks_count_lo);
    PRFIELD(s_blocks_count_hi);
    PRFIELD(s_free_blocks_count_lo);
    PRFIELD(s_free_blocks_count_hi);
    PRFIELD(s_first_data_block);
    PRFIELD(s_log_block_size);
    PRAFIELD(block_size);
    PRFIELD(s_log_cluster_size);
    PRAFIELD(cluster_size);
    PRFIELD(s_blocks_per_group);
    PRFIELD(s_inodes_per_group);
    PRFIELD(s_mtime);
    PRFIELD(s_mtime_hi);
    print_time("s_mtime", sb->s_mtime, sb->s_mtime_hi);
    PRFIELD(s_wtime);
    PRFIELD(s_wtime_hi);
    print_time("s_wtime", sb->s_wtime, sb->s_wtime_hi);
    PRFIELD(s_mkfs_time);
    PRFIELD(s_mkfs_time_hi);
    print_time("s_mkfs_time", sb->s_mkfs_time, sb->s_mkfs_time_hi);
    PRFIELD(s_mnt_count);
    PRFIELD(s_max_mnt_count);
    PRFIELD(s_state);
    PRFIELD(s_errors);
    PRFIELD(s_minor_rev_level);
    PRFIELD(s_first_ino);
    PRFIELD(s_inode_size);
    PRFIELD(s_block_group_nr);
    PRFIELD(s_feature_incompat);
    PRFIELD(s_feature_ro_compat);
    PRSTRFIELD(s_volume_name);
    PRSTRFIELD(s_last_mounted);
}

int main(int argc, char *argv[])
{
    struct ext4_super_block sb;
    FILE *fp;
    char *fname;
    long offset;
    int ret;
    int ret_code = 0;
    int block_size = 1024;
    bool is_newer;
    bool is_diff;
    long old_sb = 0;
    long uniq_sb = 0;
    long total_sb = 0;

    if (argc <= 1) {
        printf("Error: missing file name parameter\n");
        return -1;
    }

    fname = argv[1];
    if (argv[1][0] == '-') {
        switch(argv[1][1]) {
            case 'a':
                printf("Will print all superblocks\n");
                print_max_time_only = false;
                fname = argv[2];
                break;
            default:
                printf("Unknown option %c\n", argv[1][1]);
            case 'h':
                printf("Find superblocks.\n\n");
                printf("Usage: %s [OPTION] [FILE]\n\n", argv[0]);
                printf("Options:\n");
                printf("-h\t\tPrint help information.\n");
                printf("-a\t\tPrint all superblocks, not just newer ones.\n");
                return 0;
        }
    }

    printf("Opening %s\n", fname);
    fp = fopen(fname, "rb");
    if (fp == NULL) {
        printf("Error: unable to open %s: %d\nYou likely need to run as root.\n", fname, errno);
        return -2;
    }

    offset = 0;
    do {
        ret = fread(&sb, sizeof(sb), 1, fp);
        if (!ret) {
            printf("Unable to read %s at offset %ld: %d\n", fname, offset, errno);
            ret_code = -3;
            break;
        }
        if (is_good_sb(&sb, offset)) {
            is_newer = is_newer_sb(&sb);
            if (!is_newer) {
                old_sb++;
            }
            is_diff = is_different_uuid(sb.s_uuid);
            if (is_diff) {
                uniq_sb++;
                printf("\nNEW UUID DETECTED\n");
            }
            total_sb++;
            if (!print_max_time_only || is_newer || is_diff) {
                if (!print_max_time_only) {
                    printf("Printing every sb\n");
                }
                if (is_newer) {
                    printf("Printing newer sb\n");
                }
                if (is_diff) {
                    printf("Printing different uuid sb\n");
                }
                print_sb(&sb, offset);
            }
        }
        offset += block_size;
        ret = fseek(fp, offset, SEEK_SET);
    }
    while (!ret);

    printf("\nuniq_sb: %ld, old_sb: %ld, total_sb: %ld\n", uniq_sb, old_sb, total_sb);

    fclose(fp);
    return ret_code;
}

