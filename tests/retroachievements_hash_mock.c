#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

void rc_hash_init_default_cdreader(void) {}

int rc_hash_generate_from_file(char *hash, unsigned console, const char *path) {
  (void)console;
  char value = 'c';
  if (strstr(path, "one"))
    value = 'a';
  else if (strstr(path, "two"))
    value = 'b';
  else if (strstr(path, "zero"))
    value = 'd';
  memset(hash, value, 32);
  hash[32] = 0;
  return 1;
}

#ifdef __cplusplus
}
#endif
