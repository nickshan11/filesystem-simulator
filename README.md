## Design Choices:
### fs_mount
Opens a disk image, checks existence, and validates the superblock plus metadata (inodes, names, block allocation). If validation fails, it prints an error and closes the fd. Otherwise it updates mount state (mounted_fd, is_mounted, current_dir, disk name).

### fs_create
Creates a file (size > 0) or directory (size = 0) in the current directory. It finds a free inode, ensures no name collisions, and for files allocates a contiguous run of blocks via the bitmap. Inode is initialized and changes are synced back to disk.

### fs_delete
Searches for the target entry in current_dir. Files have their blocks freed, zeroed, and inode cleared. Directories are removed recursively with all children cleaned up. This guarantees no orphaned inodes or leaked blocks, and sync_sb finalizes changes.

### fs_read
Locates a file, confirms it’s not a directory, and checks block range. Maps logical to physical block, seeks to the offset, and reads 1KB into the global buffer. Files are treated as fixed arrays of blocks, with buffer as the sole I/O channel.

### fs_write
Performs the inverse of fs_read. After validation, it seeks to the correct block and writes 1KB from the global buffer. Relies on fs_buff to prepare data, keeping all disk writes mediated through the buffer.

### fs_buff
Resets the global 1KB buffer and copies user‑provided data into it. This staged buffer becomes the source for fs_write. No system calls are used.

### fs_ls
Lists contents of current_dir, printing . and .. with link counts, plus files and directories. Iterates through inodes, distinguishes types, and prints sizes or child counts. Names are fixed‑length and printed safely with null‑termination.

### fs_defrag
Compacts files by sorting inodes by start block and moving them forward to close gaps. Reads and writes each block in place, then zeroes unused blocks, rebuilds the bitmap, and syncs. Ensures all files are contiguous from block 1 onward.

### fs_cd
Changes current_dir. "." does nothing, ".." moves to parent unless at root. On success current_dir updates, otherwise an error is printed.

## System Calls Used:
### fs_mount
`access`: Used to check if the file exists. <br>
`open`: Used to open the disk file descriptor.<br>
`read`: Used to read the Superblock from the disk.<br>
`close`: Used to close the file descriptor if an error occurs or if a disk was already mounted.
### fs_create
`lseek`: (Via sync_sb) Used to move the file offset to the beginning of the disk to update the Superblock.<br>
`write`: (Via sync_sb) Used to write the updated Superblock to the disk.
### fs_delete
`lseek`: Used to seek to specific data blocks to zero them out (both directly and via the recursive_delete helper), and via sync_sb.<br>
`write`: Used to write zeros to the data blocks (both directly and via recursive_delete), and to update the Superblock via sync_sb.
### fs_read
`lseek`: Used to move the file pointer to the specific block location calculated from the inode.<br>
`read`: Used to read 1024 bytes from the disk into the buffer.
### fs_write
`lseek`: Used to move the file pointer to the specific block location calculated from the inode.<br>
`write`: Used to write the contents of the global buffer to the disk.
### fs_buff
None
### fs_ls
None
### fs_defrag
`lseek`: Used to seek to old block locations (to read) and new block locations (to write/move data).<br>
`read`: Used to read data from fragmented blocks into a temporary buffer.<br>
`write`: Used to write data to the contiguous blocks and to zero out the remaining free blocks.
### fs_cd
None

## Testing:
For testing, I relied on both the provided automated tests and manual tools. I used the supplied `python3 test.py` script to run the full suite of given tests. For manual testing, I inspected the disk image contents with `hexdump -C` to verify that block allocations, zeroed regions, and file data matched expectations after operations like create, delete, and defrag. In addition, I ran the program under Valgrind to check for memory leaks and invalid memory accesses.

## References:

https://www3.nd.edu/~pbui/teaching/cse.30341.fa18/project06.html

https://stackoverflow.com/questions/19338638/how-to-implement-defragmantation-like-method-in-file-system

https://man7.org/linux/man-pages/

https://www.geeksforgeeks.org/cpp/lseek-in-c-to-read-the-alternate-nth-byte-and-write-it-in-another-file/

CMPUT 379 Lab Slides