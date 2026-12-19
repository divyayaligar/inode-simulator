
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define MAX_INODES 20
#define MAX_BLOCKS 200
#define BLOCK_SIZE 16
#define DIRECT_POINTERS 5
#define PTRS_PER_BLOCK 4
#define MAX_FILENAME 50
#define MAX_CONTENT 1400

// ---------------- INODE STRUCTURE ----------------

typedef struct {
    int inode_number;
    int file_size;
    int permissions;
    int is_used;
    int is_open;

    int direct[DIRECT_POINTERS];

    int single_indirect;
    int double_indirect;
    int triple_indirect;
} Inode;

// ---------------- DIRECTORY STRUCTURE ----------------

typedef struct {
    char filename[MAX_FILENAME];
    int inode_number;
    int is_used;
} DirectoryEntry;

// ---------------- FILE SYSTEM STORAGE ----------------

Inode inode_table[MAX_INODES];
DirectoryEntry directory[MAX_INODES];

char data_blocks[MAX_BLOCKS][BLOCK_SIZE];

int block_used[MAX_BLOCKS];
int block_is_pointer[MAX_BLOCKS];

int pointer_table[MAX_BLOCKS][PTRS_PER_BLOCK];

// ---------------- INPUT HELPER ----------------

void read_line(char *buffer, int size) {
    if (fgets(buffer, size, stdin) == NULL) {
        buffer[0] = '\0';
        return;
    }

    buffer[strcspn(buffer, "\n")] = '\0';
}

// ---------------- INITIALIZATION ----------------

void initialize_filesystem() {

    for (int i = 0; i < MAX_INODES; i++) {

        inode_table[i].inode_number = i;
        inode_table[i].file_size = 0;
        inode_table[i].permissions = 644;
        inode_table[i].is_used = 0;
        inode_table[i].is_open = 0;

        for (int j = 0; j < DIRECT_POINTERS; j++) {
            inode_table[i].direct[j] = -1;
        }

        inode_table[i].single_indirect = -1;
        inode_table[i].double_indirect = -1;
        inode_table[i].triple_indirect = -1;

        directory[i].is_used = 0;
    }

    for (int i = 0; i < MAX_BLOCKS; i++) {

        block_used[i] = 0;
        block_is_pointer[i] = 0;

        for (int j = 0; j < PTRS_PER_BLOCK; j++) {
            pointer_table[i][j] = -1;
        }
    }

    printf("\nFile system initialized successfully!\n");
}

// ---------------- BLOCK ALLOCATION ----------------

int allocate_block(int is_pointer) {

    for (int i = 0; i < MAX_BLOCKS; i++) {

        if (block_used[i] == 0) {

            block_used[i] = 1;
            block_is_pointer[i] = is_pointer;

            memset(data_blocks[i], 0, BLOCK_SIZE);

            for (int j = 0; j < PTRS_PER_BLOCK; j++) {
                pointer_table[i][j] = -1;
            }

            return i;
        }
    }

    return -1;
}

// ---------------- BLOCK MAPPING ----------------

// Maps a logical file block through indirect pointers.

int get_indirect_block(int *root, int index,
                       int levels, int create) {

    int capacity = 1;

    for (int i = 1; i < levels; i++) {
        capacity *= PTRS_PER_BLOCK;
    }

    int position = index / capacity;
    int remaining = index % capacity;

    if (*root == -1) {

        if (!create) {
            return -1;
        }

        *root = allocate_block(1);

        if (*root == -1) {
            return -1;
        }
    }

    int current = *root;

    if (levels == 1) {

        if (pointer_table[current][position] == -1 && create) {
            pointer_table[current][position] = allocate_block(0);
        }

        return pointer_table[current][position];
    }

    return get_indirect_block(
        &pointer_table[current][position],
        remaining,
        levels - 1,
        create
    );
}

// Returns the physical data block for a logical block number.

int get_data_block(Inode *inode, int logical, int create) {

    if (logical < DIRECT_POINTERS) {

        if (inode->direct[logical] == -1 && create) {
            inode->direct[logical] = allocate_block(0);
        }

        return inode->direct[logical];
    }

    logical -= DIRECT_POINTERS;

    if (logical < PTRS_PER_BLOCK) {
        return get_indirect_block(
            &inode->single_indirect, logical, 1, create
        );
    }

    logical -= PTRS_PER_BLOCK;

    if (logical < PTRS_PER_BLOCK * PTRS_PER_BLOCK) {
        return get_indirect_block(
            &inode->double_indirect, logical, 2, create
        );
    }

    logical -= PTRS_PER_BLOCK * PTRS_PER_BLOCK;

    if (logical < PTRS_PER_BLOCK * PTRS_PER_BLOCK * PTRS_PER_BLOCK) {
        return get_indirect_block(
            &inode->triple_indirect, logical, 3, create
        );
    }

    return -1;
}

// ---------------- BLOCK DEALLOCATION ----------------

void free_indirect(int block, int levels) {

    if (block == -1) {
        return;
    }

    for (int i = 0; i < PTRS_PER_BLOCK; i++) {

        int child = pointer_table[block][i];

        if (child != -1) {

            if (levels == 1) {
                block_used[child] = 0;
                block_is_pointer[child] = 0;
            } else {
                free_indirect(child, levels - 1);
            }
        }
    }

    block_used[block] = 0;
    block_is_pointer[block] = 0;
}

void free_inode_blocks(Inode *inode) {

    for (int i = 0; i < DIRECT_POINTERS; i++) {

        if (inode->direct[i] != -1) {
            block_used[inode->direct[i]] = 0;
        }

        inode->direct[i] = -1;
    }

    free_indirect(inode->single_indirect, 1);
    free_indirect(inode->double_indirect, 2);
    free_indirect(inode->triple_indirect, 3);

    inode->single_indirect = -1;
    inode->double_indirect = -1;
    inode->triple_indirect = -1;
}

// ---------------- FILE WRITING ----------------

int write_file_data(Inode *inode, const char *content) {

    int length = strlen(content);
    int required = (length + BLOCK_SIZE - 1) / BLOCK_SIZE;

    if (required > DIRECT_POINTERS +
        PTRS_PER_BLOCK +
        PTRS_PER_BLOCK * PTRS_PER_BLOCK +
        PTRS_PER_BLOCK * PTRS_PER_BLOCK * PTRS_PER_BLOCK) {

        printf("File is too large!\n");
        return 0;
    }

    free_inode_blocks(inode);
    inode->file_size = 0;

    for (int i = 0; i < required; i++) {

        int block = get_data_block(inode, i, 1);

        if (block == -1) {

            printf("Not enough free blocks!\n");

            free_inode_blocks(inode);
            inode->file_size = 0;

            return 0;
        }

        int start = i * BLOCK_SIZE;
        int remaining = length - start;
        int amount = remaining < BLOCK_SIZE ? remaining : BLOCK_SIZE;

        memcpy(data_blocks[block], content + start, amount);
    }

    inode->file_size = length;

    return 1;
}

// ---------------- FILE READING ----------------

void read_file_data(Inode *inode) {

    printf("\nFile content: ");

    for (int i = 0; i < inode->file_size; i++) {

        int logical = i / BLOCK_SIZE;
        int offset = i % BLOCK_SIZE;

        int block = get_data_block(inode, logical, 0);

        if (block == -1) {
            printf("\nFile block missing!\n");
            return;
        }

        putchar(data_blocks[block][offset]);
    }

    printf("\n");
}

// ---------------- DIRECTORY SEARCH ----------------

int find_file(const char *filename) {

    for (int i = 0; i < MAX_INODES; i++) {

        if (directory[i].is_used &&
            strcmp(directory[i].filename, filename) == 0) {

            return directory[i].inode_number;
        }
    }

    return -1;
}

// ---------------- CREATE FILE ----------------

void create_file() {

    char filename[MAX_FILENAME];
    char content[MAX_CONTENT];

    printf("\nEnter filename: ");
    read_line(filename, sizeof(filename));

    if (strlen(filename) == 0) {
        printf("Invalid filename!\n");
        return;
    }

    if (find_file(filename) != -1) {
        printf("File already exists!\n");
        return;
    }

    printf("Enter file content: ");
    read_line(content, sizeof(content));

    int index = -1;

    for (int i = 0; i < MAX_INODES; i++) {

        if (!inode_table[i].is_used) {
            index = i;
            break;
        }
    }

    if (index == -1) {
        printf("No free inodes available!\n");
        return;
    }

    inode_table[index].is_used = 1;

    if (!write_file_data(&inode_table[index], content)) {
        inode_table[index].is_used = 0;
        return;
    }

    strcpy(directory[index].filename, filename);
    directory[index].inode_number = index;
    directory[index].is_used = 1;

    printf("\nFile created successfully!\n");
    printf("Allocated inode: %d\n", index);
}

// ---------------- OPEN FILE ----------------

void open_file() {

    char filename[MAX_FILENAME];

    printf("\nEnter filename: ");
    read_line(filename, sizeof(filename));

    int index = find_file(filename);

    if (index == -1) {
        printf("File not found!\n");
        return;
    }

    inode_table[index].is_open = 1;

    printf("File opened successfully!\n");
}

// ---------------- CLOSE FILE ----------------

void close_file() {

    char filename[MAX_FILENAME];

    printf("\nEnter filename: ");
    read_line(filename, sizeof(filename));

    int index = find_file(filename);

    if (index == -1) {
        printf("File not found!\n");
        return;
    }

    inode_table[index].is_open = 0;

    printf("File closed successfully!\n");
}

// ---------------- READ FILE ----------------

void read_file() {

    char filename[MAX_FILENAME];

    printf("\nEnter filename: ");
    read_line(filename, sizeof(filename));

    int index = find_file(filename);

    if (index == -1) {
        printf("File not found!\n");
        return;
    }

    if (!inode_table[index].is_open) {
        printf("Open the file first!\n");
        return;
    }

    read_file_data(&inode_table[index]);
}

// ---------------- WRITE FILE ----------------

void write_file() {

    char filename[MAX_FILENAME];
    char content[MAX_CONTENT];

    printf("\nEnter filename: ");
    read_line(filename, sizeof(filename));

    int index = find_file(filename);

    if (index == -1) {
        printf("File not found!\n");
        return;
    }

    if (!inode_table[index].is_open) {
        printf("Open the file first!\n");
        return;
    }

    printf("Enter new content: ");
    read_line(content, sizeof(content));

    if (write_file_data(&inode_table[index], content)) {
        printf("File updated successfully!\n");
    }
}

// ---------------- DELETE FILE ----------------

void delete_file() {

    char filename[MAX_FILENAME];

    printf("\nEnter filename: ");
    read_line(filename, sizeof(filename));

    int index = find_file(filename);

    if (index == -1) {
        printf("File not found!\n");
        return;
    }

    free_inode_blocks(&inode_table[index]);

    inode_table[index].is_used = 0;
    inode_table[index].is_open = 0;
    inode_table[index].file_size = 0;

    directory[index].is_used = 0;

    printf("File deleted successfully!\n");
}

// ---------------- RENAME FILE ----------------

void rename_file() {

    char old_name[MAX_FILENAME];
    char new_name[MAX_FILENAME];

    printf("\nEnter current filename: ");
    read_line(old_name, sizeof(old_name));

    int index = find_file(old_name);

    if (index == -1) {
        printf("File not found!\n");
        return;
    }

    printf("Enter new filename: ");
    read_line(new_name, sizeof(new_name));

    if (strlen(new_name) == 0 || find_file(new_name) != -1) {
        printf("Invalid or existing filename!\n");
        return;
    }

    strcpy(directory[index].filename, new_name);

    printf("File renamed successfully!\n");
}

// ---------------- DISPLAY INODE TABLE ----------------

void display_inode_table() {

    printf("\n========== INODE TABLE ==========\n");

    for (int i = 0; i < MAX_INODES; i++) {

        if (inode_table[i].is_used) {

            printf("\nInode Number: %d\n", i);
            printf("Filename: %s\n", directory[i].filename);
            printf("File Size: %d bytes\n", inode_table[i].file_size);
            printf("Permissions: %d\n", inode_table[i].permissions);
            printf("Open Status: %s\n",
                inode_table[i].is_open ? "Open" : "Closed");

            printf("Direct Pointers: ");

            for (int j = 0; j < DIRECT_POINTERS; j++) {
                printf("%d ", inode_table[i].direct[j]);
            }

            printf("\nSingle Indirect: %d",
                inode_table[i].single_indirect);

            printf("\nDouble Indirect: %d",
                inode_table[i].double_indirect);

            printf("\nTriple Indirect: %d\n",
                inode_table[i].triple_indirect);

            printf("--------------------------------\n");
        }
    }
}

// ---------------- DISPLAY DIRECTORY ----------------

void display_directory() {

    printf("\n========== ROOT DIRECTORY ==========\n");

    for (int i = 0; i < MAX_INODES; i++) {

        if (directory[i].is_used) {

            printf("Filename: %-20s Inode: %d\n",
                directory[i].filename,
                directory[i].inode_number);
        }
    }
}

// ---------------- DISPLAY BLOCKS ----------------

void display_blocks() {

    printf("\n========== DATA BLOCK STATUS ==========\n");

    for (int i = 0; i < MAX_BLOCKS; i++) {

        if (block_used[i]) {

            printf("Block %d : %s\n",
                i,
                block_is_pointer[i] ?
                "Pointer Block" : "Data Block");
        }
    }

    printf("\nFree blocks: ");

    int free_count = 0;

    for (int i = 0; i < MAX_BLOCKS; i++) {
        if (!block_used[i]) {
            free_count++;
        }
    }

    printf("%d / %d\n", free_count, MAX_BLOCKS);
}

// ---------------- MAIN MENU ----------------

int main() {

    int choice;
    char input[20];

    initialize_filesystem();

    while (1) {

        printf("\n\n====================================\n");
        printf("       INODE FILE SYSTEM SIMULATOR\n");
        printf("====================================\n");

        printf("1. Create File\n");
        printf("2. Open File\n");
        printf("3. Read File\n");
        printf("4. Write File\n");
        printf("5. Close File\n");
        printf("6. Delete File\n");
        printf("7. Rename File\n");
        printf("8. Display Inode Table\n");
        printf("9. Display Directory\n");
        printf("10. Display Data Blocks\n");
        printf("11. Exit\n");

        printf("\nEnter your choice: ");

        read_line(input, sizeof(input));
        choice = atoi(input);

        switch (choice) {

            case 1:
                create_file();
                break;

            case 2:
                open_file();
                break;

            case 3:
                read_file();
                break;

            case 4:
                write_file();
                break;

            case 5:
                close_file();
                break;

            case 6:
                delete_file();
                break;

            case 7:
                rename_file();
                break;

            case 8:
                display_inode_table();
                break;

            case 9:
                display_directory();
                break;

            case 10:
                display_blocks();
                break;

            case 11:
                printf("\nExiting simulator. Goodbye!\n");
                return 0;

            default:
                printf("\nInvalid choice! Try again.\n");
        }
    }

    return 0;
}

