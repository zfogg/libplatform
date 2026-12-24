#include <libplatform/filesystem.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
  config_file_list_t list = {0};
  list.files = calloc(2, sizeof(*list.files));
  if (!list.files)
    return 1;
  list.count = list.capacity = 2;
  for (size_t i = 0; i < list.count; ++i) {
    list.files[i].path = malloc(8);
    if (!list.files[i].path) {
      config_file_list_destroy(&list);
      return 1;
    }
    memcpy(list.files[i].path, "config", 7);
  }
  config_file_list_destroy(&list);
  if (list.files || list.count || list.capacity)
    return 1;
  config_file_list_destroy(&list);
  return 0;
}
