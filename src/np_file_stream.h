/* NP01: libretro file streams mapped onto stdio */
#ifndef NP_FILE_STREAM_H
#define NP_FILE_STREAM_H
#include <stdio.h>
#include <stdint.h>
typedef FILE RFILE;
#define RETRO_VFS_FILE_ACCESS_READ 1
#define RETRO_VFS_FILE_ACCESS_WRITE 2
#define RETRO_VFS_FILE_ACCESS_HINT_NONE 0
static inline RFILE *filestream_open(const char *p, unsigned mode, unsigned hints) { (void)hints; return fopen(p, (mode & RETRO_VFS_FILE_ACCESS_WRITE) ? "wb" : "rb"); }
static inline int64_t filestream_read(RFILE *f, void *b, int64_t n) { return (int64_t)fread(b, 1, (size_t)n, f); }
static inline int64_t filestream_write(RFILE *f, const void *b, int64_t n) { return (int64_t)fwrite(b, 1, (size_t)n, f); }
static inline int filestream_close(RFILE *f) { return fclose(f); }
#endif
