#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
int main() {
  int fd = shm_open("/tmp/db_replication_sync_shm", O_CREAT|O_EXCL|O_RDWR, 0644);
  if (fd == -1) { 
    printf("❌ shm_open failed: %s (errno=%d)\n", strerror(errno), errno);
    return 1; 
  }
  printf("✅ shm_open worked, fd=%d\n", fd);
  shm_unlink("/tmp/db_replication_sync_shm");
  return 0;
}
