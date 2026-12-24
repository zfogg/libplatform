#include "../lib/posix/terminal.h"

#include <signal.h>
#include <stdio.h>
#include <unistd.h>

int main(void) {
  int gate[2];
  if (pipe(gate) != 0)
    return 1;
  close(gate[0]);
  struct sigaction ignore = {.sa_handler = SIG_IGN}, previous;
  sigemptyset(&ignore.sa_mask);
  if (sigaction(SIGPIPE, &ignore, &previous) != 0)
    return 1;
  bool released = terminal_release_subprocess_gate(gate[1]);
  int restored = sigaction(SIGPIPE, &previous, NULL);
  close(gate[1]);
  if (restored != 0 || released) {
    fprintf(stderr, "closed subprocess gate was not handled correctly\n");
    return 1;
  }
  return 0;
}
