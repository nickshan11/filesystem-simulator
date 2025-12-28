#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <ctype.h>

#include "fs-sim.h"

Superblock sb;        
uint8_t buffer[1024]; 
int mounted_fd = -1;  
int current_dir = 127; 
int is_mounted = 0;   
char mounted_disk_name[256]; 


int get_block_status(uint8_t *list, int block_idx) {
    int byte_idx = block_idx / 8;
    int bit_idx = 7 - (block_idx % 8); 
    return (list[byte_idx] >> bit_idx) & 1;
}

void set_block_status(uint8_t *list, int block_idx, int status) {
    int byte_idx = block_idx / 8;
    int bit_idx = 7 - (block_idx % 8);
    if (status) {
        list[byte_idx] |= (1 << bit_idx);
    } else {
        list[byte_idx] &= ~(1 << bit_idx);
    }
}

int is_inode_used(int idx) { return (sb.inode[idx].isused_size & 0x80) != 0; }
int get_inode_size(int idx) { return sb.inode[idx].isused_size & 0x7F; }
int is_inode_dir(int idx) { return (sb.inode[idx].isdir_parent & 0x80) != 0; }
int get_inode_parent(int idx) { return sb.inode[idx].isdir_parent & 0x7F; }

void set_inode(int idx, int used, int size, int start, int is_dir, int parent) {
    sb.inode[idx].isused_size = (used ? 0x80 : 0) | (size & 0x7F);
    sb.inode[idx].start_block = start;
    sb.inode[idx].isdir_parent = (is_dir ? 0x80 : 0) | (parent & 0x7F);
}

void sync_sb() {
    if (mounted_fd != -1) {
        lseek(mounted_fd, 0, SEEK_SET);
        write(mounted_fd, &sb, sizeof(Superblock));
    }
}

void recursive_delete(int parent_idx) {
    for (int i = 0; i < 126; i++) {
        if (is_inode_used(i) && get_inode_parent(i) == parent_idx) {
            if (is_inode_dir(i)) {
                recursive_delete(i);
            } else {
                int start = sb.inode[i].start_block;
                int size = get_inode_size(i);
                for (int b = 0; b < size; b++) {
                    set_block_status(sb.free_block_list, start + b, 0);
                    uint8_t zeros[1024] = {0};
                    lseek(mounted_fd, (start + b) * 1024, SEEK_SET);
                    write(mounted_fd, zeros, 1024);
                }
            }
            memset(&sb.inode[i], 0, sizeof(Inode));
        }
    }
}

void print_name_safe(char name[5]) {
    char temp[6];
    memcpy(temp, name, 5);
    temp[5] = '\0';
    printf("%-5s", temp);
}


int main(int argc, char *argv[]) {
    if (argc < 2) return 1;

    FILE *cmd_file = fopen(argv[1], "r");
    if (!cmd_file) return 1;

    memset(buffer, 0, 1024);

    char line[2048];
    int line_num = 0;

    while (fgets(line, sizeof(line), cmd_file)) {
        line_num++;
        line[strcspn(line, "\n")] = 0;
        if (strlen(line) == 0) continue;

        char cmd_type;
        char arg1[256] = {0};
        char arg2[256] = {0};
        int args_count = 0;

        char line_copy[2048];
        strcpy(line_copy, line);
        
        char *token = strtok(line_copy, " ");
        if (!token) continue;
        
        cmd_type = token[0];
        char *t;
        while ((t = strtok(NULL, " "))) {
            if (args_count == 0) strncpy(arg1, t, 255);
            else if (args_count == 1) strncpy(arg2, t, 255);
            args_count++;
        }

        int syntax_error = 0;
        switch (cmd_type) {
            case 'M':
                if (args_count != 1) syntax_error = 1;
                break;
            case 'C':
                if (args_count != 2) syntax_error = 1;
                else {
                    if (strlen(arg1) > 5) syntax_error = 1;
                    int size = atoi(arg2);
                    if (size < 0 || size > 127) syntax_error = 1;
                }
                break;
            case 'D':
                if (args_count != 1) syntax_error = 1;
                else if (strlen(arg1) > 5) syntax_error = 1;
                break;
            case 'R':
            case 'W':
                if (args_count != 2) syntax_error = 1;
                else {
                    if (strlen(arg1) > 5) syntax_error = 1;
                    int blk = atoi(arg2);
                    if (blk < 0 || blk > 126) syntax_error = 1;
                }
                break;
            case 'B':
                // Check if B has content. Use original line to check for space.
                {
                    char *p = strchr(line, ' ');
                    if (!p) syntax_error = 1; // No space means no args
                    else if (strlen(p + 1) > 1024) syntax_error = 1;
                }
                break;
            case 'L':
            case 'O':
                if (args_count != 0) syntax_error = 1;
                break;
            case 'Y':
                if (args_count != 1) syntax_error = 1;
                else if (strlen(arg1) > 5) syntax_error = 1;
                break;
            default:
                syntax_error = 1;
        }

        if (syntax_error) {
            fprintf(stderr, "Command Error: %s, %d\n", argv[1], line_num);
            continue;
        }


        if (!is_mounted && cmd_type != 'M') {
            fprintf(stderr, "Error: No file system is mounted\n");
            continue;
        }


        switch (cmd_type) {
            case 'M':
                fs_mount(arg1);
                break;
            case 'C':
                fs_create(arg1, atoi(arg2));
                break;
            case 'D':
                fs_delete(arg1);
                break;
            case 'R':
                fs_read(arg1, atoi(arg2));
                break;
            case 'W':
                fs_write(arg1, atoi(arg2));
                break;
            case 'B':
                {
                    char *p = strchr(line, ' ');
                    if (p) fs_buff((uint8_t*)(p + 1));
                }
                break;
            case 'L':
                fs_ls();
                break;
            case 'O':
                fs_defrag();
                break;
            case 'Y':
                fs_cd(arg1);
                break;
        }
    }

    if (mounted_fd != -1) close(mounted_fd);
    fclose(cmd_file);
    return 0;
}

// fs functions
void fs_mount(char *name) {
    if (access(name, F_OK) == -1) {
        fprintf(stderr, "Error: Cannot find disk %s\n", name);
        return;
    }

    int fd = open(name, O_RDWR);
    if (fd == -1) {
        fprintf(stderr, "Error: Cannot find disk %s\n", name);
        return;
    }

    Superblock temp_sb;
    if (read(fd, &temp_sb, sizeof(Superblock)) != sizeof(Superblock)) {
        close(fd);
        fprintf(stderr, "Error: Cannot read superblock from %s\n", name);
        return;
    }

    for (int i = 0; i < 126; i++) {
        int used = (temp_sb.inode[i].isused_size & 0x80) != 0;
        if (!used) {
            int is_zero = 1;
            if (temp_sb.inode[i].isused_size != 0) is_zero = 0;
            if (temp_sb.inode[i].start_block != 0) is_zero = 0;
            if (temp_sb.inode[i].isdir_parent != 0) is_zero = 0;
            for(int k=0; k<5; k++) if(temp_sb.inode[i].name[k] != 0) is_zero = 0;
            if (!is_zero) { fprintf(stderr, "Error: File system in %s is inconsistent (error code: 1)\n", name); close(fd); return; }
        } else {
            if (temp_sb.inode[i].name[0] == 0) { fprintf(stderr, "Error: File system in %s is inconsistent (error code: 1)\n", name); close(fd); return; }
        }
    }

    for (int i = 0; i < 126; i++) {
        int used = (temp_sb.inode[i].isused_size & 0x80) != 0;
        int is_dir = (temp_sb.inode[i].isdir_parent & 0x80) != 0;
        if (used && !is_dir) {
            int start = temp_sb.inode[i].start_block;
            int size = temp_sb.inode[i].isused_size & 0x7F;
            if (start < 1 || start > 127 || (start + size > 128)) { fprintf(stderr, "Error: File system in %s is inconsistent (error code: 2)\n", name); close(fd); return; }
        }
    }

    for (int i = 0; i < 126; i++) {
        int used = (temp_sb.inode[i].isused_size & 0x80) != 0;
        int is_dir = (temp_sb.inode[i].isdir_parent & 0x80) != 0;
        if (used && is_dir) {
            int size = temp_sb.inode[i].isused_size & 0x7F;
            int start = temp_sb.inode[i].start_block;
            if (size != 0 || start != 0) { fprintf(stderr, "Error: File system in %s is inconsistent (error code: 3)\n", name); close(fd); return; }
        }
    }

    for (int i = 0; i < 126; i++) {
        if ((temp_sb.inode[i].isused_size & 0x80)) {
            int parent = temp_sb.inode[i].isdir_parent & 0x7F;
            if (parent == i || parent == 126) { fprintf(stderr, "Error: File system in %s is inconsistent (error code: 4)\n", name); close(fd); return; }
            if (parent >= 0 && parent <= 125) {
                int p_used = (temp_sb.inode[parent].isused_size & 0x80);
                int p_dir = (temp_sb.inode[parent].isdir_parent & 0x80);
                if (!p_used || !p_dir) { fprintf(stderr, "Error: File system in %s is inconsistent (error code: 4)\n", name); close(fd); return; }
            }
        }
    }

    for (int i = 0; i < 126; i++) {
        if ((temp_sb.inode[i].isused_size & 0x80)) {
            for (int j = i + 1; j < 126; j++) {
                if ((temp_sb.inode[j].isused_size & 0x80)) {
                    int p1 = temp_sb.inode[i].isdir_parent & 0x7F;
                    int p2 = temp_sb.inode[j].isdir_parent & 0x7F;
                    if (p1 == p2) {
                        if (strncmp(temp_sb.inode[i].name, temp_sb.inode[j].name, 5) == 0) { fprintf(stderr, "Error: File system in %s is inconsistent (error code: 5)\n", name); close(fd); return; }
                    }
                }
            }
        }
    }

    uint8_t computed_list[16] = {0};
    set_block_status(computed_list, 0, 1); 

    for (int i = 0; i < 126; i++) {
        int used = (temp_sb.inode[i].isused_size & 0x80) != 0;
        int is_dir = (temp_sb.inode[i].isdir_parent & 0x80) != 0;
        if (used && !is_dir) {
            int start = temp_sb.inode[i].start_block;
            int size = temp_sb.inode[i].isused_size & 0x7F;
            for (int b = 0; b < size; b++) {
                int block = start + b;
                if (get_block_status(computed_list, block)) { fprintf(stderr, "Error: File system in %s is inconsistent (error code: 6)\n", name); close(fd); return; }
                set_block_status(computed_list, block, 1);
            }
        }
    }

    for (int k = 0; k < 16; k++) {
        if (computed_list[k] != temp_sb.free_block_list[k]) { fprintf(stderr, "Error: File system in %s is inconsistent (error code: 6)\n", name); close(fd); return; }
    }

    if (mounted_fd != -1) close(mounted_fd);
    mounted_fd = fd;
    sb = temp_sb;
    is_mounted = 1;
    current_dir = 127;
    strcpy(mounted_disk_name, name);
}

void fs_create(char name[5], int size) {
    int is_dir = (size == 0);
    int free_inode_idx = -1;
    for (int i = 0; i < 126; i++) {
        if (!is_inode_used(i)) { free_inode_idx = i; break; }
    }
    if (free_inode_idx == -1) {
        fprintf(stderr, "Error: Superblock in disk %s is full, cannot create %s\n", mounted_disk_name, name);
        return;
    }

    for (int i = 0; i < 126; i++) {
        if (is_inode_used(i) && get_inode_parent(i) == current_dir) {
            if (strncmp(sb.inode[i].name, name, 5) == 0) { fprintf(stderr, "Error: File or directory %s already exists\n", name); return; }
        }
    }
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        fprintf(stderr, "Error: File or directory %s already exists\n", name);
        return;
    }

    int start_block = 0;
    if (!is_dir) {
        int best_start = -1;
        for (int i = 1; i <= 128 - size; i++) {
            int fit = 1;
            for (int k = 0; k < size; k++) {
                if (get_block_status(sb.free_block_list, i + k)) { fit = 0; break; }
            }
            if (fit) { best_start = i; break; }
        }
        if (best_start == -1) {
            fprintf(stderr, "Error: Cannot allocate %d blocks on %s\n", size, mounted_disk_name);
            return;
        }
        start_block = best_start;
    }

    memset(sb.inode[free_inode_idx].name, 0, 5);
    strncpy(sb.inode[free_inode_idx].name, name, 5);
    set_inode(free_inode_idx, 1, size, start_block, is_dir, current_dir);

    if (!is_dir) {
        for (int k = 0; k < size; k++) { set_block_status(sb.free_block_list, start_block + k, 1); }
    }
    sync_sb();
}

void fs_delete(char name[5]) {
    int target_idx = -1;
    for (int i = 0; i < 126; i++) {
        if (is_inode_used(i) && get_inode_parent(i) == current_dir) {
            if (strncmp(sb.inode[i].name, name, 5) == 0) { target_idx = i; break; }
        }
    }

    if (target_idx == -1) {
        fprintf(stderr, "Error: File or directory %s does not exist\n", name);
        return;
    }

    if (is_inode_dir(target_idx)) {
        recursive_delete(target_idx);
    } else {
        int start = sb.inode[target_idx].start_block;
        int size = get_inode_size(target_idx);
        for (int b = 0; b < size; b++) {
            set_block_status(sb.free_block_list, start + b, 0);
            uint8_t zeros[1024] = {0};
            lseek(mounted_fd, (start + b) * 1024, SEEK_SET);
            write(mounted_fd, zeros, 1024);
        }
    }
    memset(&sb.inode[target_idx], 0, sizeof(Inode));
    sync_sb();
}

void fs_read(char name[5], int block_num) {
    int target_idx = -1;
    for (int i = 0; i < 126; i++) {
        if (is_inode_used(i) && get_inode_parent(i) == current_dir) {
            if (strncmp(sb.inode[i].name, name, 5) == 0) { target_idx = i; break; }
        }
    }

    if (target_idx == -1 || is_inode_dir(target_idx)) {
        fprintf(stderr, "Error: File %s does not exist\n", name);
        return;
    }

    int size = get_inode_size(target_idx);
    if (block_num < 0 || block_num >= size) {
        fprintf(stderr, "Error: %s does not have block %d\n", name, block_num);
        return;
    }

    int actual_block = sb.inode[target_idx].start_block + block_num;
    lseek(mounted_fd, actual_block * 1024, SEEK_SET);
    read(mounted_fd, buffer, 1024);
}

void fs_write(char name[5], int block_num) {
    int target_idx = -1;
    for (int i = 0; i < 126; i++) {
        if (is_inode_used(i) && get_inode_parent(i) == current_dir) {
            if (strncmp(sb.inode[i].name, name, 5) == 0) { target_idx = i; break; }
        }
    }

    if (target_idx == -1 || is_inode_dir(target_idx)) {
        fprintf(stderr, "Error: File %s does not exist\n", name);
        return;
    }

    int size = get_inode_size(target_idx);
    if (block_num < 0 || block_num >= size) {
        fprintf(stderr, "Error: %s does not have block %d\n", name, block_num);
        return;
    }

    int actual_block = sb.inode[target_idx].start_block + block_num;
    lseek(mounted_fd, actual_block * 1024, SEEK_SET);
    write(mounted_fd, buffer, 1024);
}

void fs_buff(uint8_t buff[1024]) {
    memset(buffer, 0, 1024);
    if (buff) strncpy((char*)buffer, (char*)buff, 1024);
}

void fs_ls(void) {
    int dot_count = 2; 
    for (int i = 0; i < 126; i++) {
        if (is_inode_used(i) && get_inode_parent(i) == current_dir) dot_count++;
    }

    int dotdot_count = 2;
    int parent_of_curr = 127;
    if (current_dir != 127) parent_of_curr = get_inode_parent(current_dir);
    
    // Logic: Count children of parent_of_curr
    for (int i = 0; i < 126; i++) {
        if (is_inode_used(i) && get_inode_parent(i) == parent_of_curr) dotdot_count++;
    }

    printf("%-5s %3d\n", ".", dot_count);
    printf("%-5s %3d\n", "..", dotdot_count);

    for (int i = 0; i < 126; i++) {
        if (is_inode_used(i) && get_inode_parent(i) == current_dir) {
            if (is_inode_dir(i)) {
                int sub_children = 2;
                for (int j = 0; j < 126; j++) {
                    if (is_inode_used(j) && get_inode_parent(j) == i) sub_children++;
                }
                print_name_safe(sb.inode[i].name);
                printf(" %3d\n", sub_children);
            } else {
                print_name_safe(sb.inode[i].name);
                printf(" %3d KB\n", get_inode_size(i));
            }
        }
    }
}

void fs_defrag(void) {
    struct FileInfo { int inode_idx; int start; } files[126];
    int count = 0;
    for (int i = 0; i < 126; i++) {
        if (is_inode_used(i) && !is_inode_dir(i)) {
            files[count].inode_idx = i;
            files[count].start = sb.inode[i].start_block;
            count++;
        }
    }

    for (int i = 0; i < count - 1; i++) {
        for (int j = 0; j < count - i - 1; j++) {
            if (files[j].start > files[j+1].start) {
                struct FileInfo temp = files[j];
                files[j] = files[j+1];
                files[j+1] = temp;
            }
        }
    }

    int current_free_block = 1;
    uint8_t move_buf[1024];

    for (int i = 0; i < count; i++) {
        int idx = files[i].inode_idx;
        int size = get_inode_size(idx);
        int old_start = sb.inode[idx].start_block;

        if (old_start != current_free_block) {
            for (int b = 0; b < size; b++) {
                lseek(mounted_fd, (old_start + b) * 1024, SEEK_SET);
                read(mounted_fd, move_buf, 1024);
                lseek(mounted_fd, (current_free_block + b) * 1024, SEEK_SET);
                write(mounted_fd, move_buf, 1024);
            }
            sb.inode[idx].start_block = current_free_block;
        }
        current_free_block += size;
    }

    uint8_t zeros[1024] = {0};
    for (int b = current_free_block; b < 128; b++) {
        lseek(mounted_fd, b * 1024, SEEK_SET);
        write(mounted_fd, zeros, 1024);
    }

    memset(sb.free_block_list, 0, 16);
    set_block_status(sb.free_block_list, 0, 1);
    for (int i = 0; i < count; i++) {
        int idx = files[i].inode_idx;
        int start = sb.inode[idx].start_block;
        int size = get_inode_size(idx);
        for (int b = 0; b < size; b++) {
            set_block_status(sb.free_block_list, start + b, 1);
        }
    }
    sync_sb();
}

void fs_cd(char name[5]) {
    if (strcmp(name, ".") == 0) return;
    if (strcmp(name, "..") == 0) {
        if (current_dir != 127) current_dir = get_inode_parent(current_dir);
        return;
    }

    int found_idx = -1;
    for (int i = 0; i < 126; i++) {
        if (is_inode_used(i) && get_inode_parent(i) == current_dir) {
            if (strncmp(sb.inode[i].name, name, 5) == 0) { found_idx = i; break; }
        }
    }

    if (found_idx == -1 || !is_inode_dir(found_idx)) {
        fprintf(stderr, "Error: Directory %s does not exist\n", name);
        return;
    }
    current_dir = found_idx;
}