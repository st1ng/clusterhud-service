/* freeport - prints a UDP port on 127.0.0.1 that is free now (never 42890). */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

int main(void) {
  int tries;
  for (tries = 0; tries < 50; tries++) {
    struct sockaddr_in a;
    socklen_t l = sizeof a;
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return 1;
    a.sin_family = AF_INET;
    a.sin_port = 0;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&a, sizeof a) == 0 && getsockname(s, (struct sockaddr *)&a, &l) == 0) {
      int port = ntohs(a.sin_port);
      close(s);
      if (port != 42890) { printf("%d\n", port); return 0; }
    } else close(s);
  }
  return 1;
}
